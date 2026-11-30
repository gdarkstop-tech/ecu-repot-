// hq_bench: measures how fast the ESP32-S3 draws the colour (480 x 320) screens.
//
// No display is needed: every screen is drawn into a frame buffer in PSRAM, as the robot will do
// for the 3.5" ILI9488, and the time per screen is printed on the USB serial port (115200).
// It also times BMO's chess move at each level. Nothing else is touched: no Wi-Fi, no audio,
// and the motor/servo pins are held LOW like in every firmware of this project.
//
//   pio run -e hq_bench -t upload && pio device monitor -e hq_bench
#include <Arduino.h>
#include <esp_heap_caps.h>

#include "board_safety.h"
#include "chess.h"
#include "pong.h"
#include "snake.h"
#include "ui_games.h"
#include "ui_pad.h"
#include "xo.h"

using namespace games;

// BMO's chess search recurses (about 1-2 KB of stack per ply): give the loop task room.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

static uint8_t* g_frame = nullptr;  // 480 x 320 x 3 = 460 800 bytes, in PSRAM
static uint8_t* g_band = nullptr;   // one 480 x 40 strip in internal RAM (57 600 bytes)
static chess::ChessGame* g_chess = nullptr;

static uint32_t checksum(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;  // FNV-1a: identical renders give identical numbers on PC and robot
  for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

template <typename Draw>
static void bench(const char* name, Draw draw) {
  gfx::Canvas full(g_frame, ui::kW, ui::kH);
  uint32_t t0 = micros();
  draw(full);
  uint32_t fullUs = micros() - t0;
  uint32_t stripUs = 0;
  for (int y = 0; y < ui::kH; y += 40) {
    gfx::Canvas band(g_band, ui::kW, ui::kH, gfx::Rect{0, y, ui::kW, 40});
    uint32_t t1 = micros();
    draw(band);
    stripUs += micros() - t1;
  }
  Serial.printf("  %-12s full %4lu ms   in 8 strips %4lu ms   checksum %08lx\n", name, (unsigned long)(fullUs / 1000),
                (unsigned long)(stripUs / 1000), (unsigned long)checksum(g_frame, (size_t)ui::kW * ui::kH * 3));
}

void setup() {
  boardSafeOutputs();  // motor driver inputs + servo signal LOW, before anything else
  Serial.begin(115200);
  delay(1500);
  Serial.println("\nhq_bench: colour screen drawing speed on this ESP32-S3 (no display attached)");
  g_frame = (uint8_t*)heap_caps_malloc((size_t)ui::kW * ui::kH * 3, MALLOC_CAP_SPIRAM);
  g_band = (uint8_t*)heap_caps_malloc((size_t)ui::kW * 40 * 3, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  g_chess = (chess::ChessGame*)heap_caps_malloc(sizeof(chess::ChessGame), MALLOC_CAP_SPIRAM);
  if (!g_frame || !g_band || !g_chess) {
    Serial.println("FAILED: not enough memory (is PSRAM enabled?)");
    return;
  }
  new (g_chess) chess::ChessGame();
  Serial.printf("PSRAM free %u bytes, internal free %u bytes\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

void loop() {
  if (!g_frame || !g_band || !g_chess) {
    delay(1000);
    return;
  }
  static Xo xo;
  xo.reset();
  xo.play(0), xo.play(4), xo.play(1), xo.play(8), xo.play(2);
  g_chess->newGame();
  g_chess->play(chess::squareOf(4, 1), chess::squareOf(4, 3));
  static Snake sn;
  sn.reset(22, 13, 3);
  static Pong pg;
  pg.reset(true);
  ui::PlayerInfo who;
  ui::ChessUi cu;
  cu.cursor = chess::squareOf(4, 3);
  ui::PadView pv;
  pv.connected[0] = true;
  pv.state.buttons = robot::kPadA;
  ui::MenuItem items[4] = {{"XO", "1-2 players", 0}, {"Chess", "1-2 players", 1}, {"Snake", "Eat and grow", 2},
                           {"Ping Pong", "1-2 players", 3}};
  Serial.println("Drawing each screen (time to fill the frame buffer; sending it to the panel is extra):");
  bench("menu", [&](gfx::Canvas& c) { ui::drawGameMenu(c, items, 4, 1); });
  bench("xo", [&](gfx::Canvas& c) { ui::drawXo(c, xo, who); });
  bench("chess", [&](gfx::Canvas& c) { ui::drawChess(c, *g_chess, cu, who); });
  bench("snake", [&](gfx::Canvas& c) { ui::drawSnake(c, sn); });
  bench("pong", [&](gfx::Canvas& c) { ui::drawPong(c, pg, who); });
  bench("controller", [&](gfx::Canvas& c) { ui::drawPadScreen(c, pv); });

  Serial.println("BMO's chess move from the opening (1. e4):");
  for (Difficulty d : {Difficulty::Easy, Difficulty::Medium, Difficulty::Hard}) {
    Rng rng(1);
    uint32_t t0 = millis();
    chess::SearchResult r = chess::search(const_cast<chess::Position&>(g_chess->pos()), chess::limitsFor(d), rng);
    char san[8];
    chess::toSan(g_chess->pos(), r.best, san, sizeof(san));
    Serial.printf("  %-6s %-6s depth %d, %lu nodes, %lu ms\n", ui::levelName(d), san, r.depth, (unsigned long)r.nodes,
                  (unsigned long)(millis() - t0));
  }
  Serial.println("done; repeating in 10 s\n");
  delay(10000);
}
