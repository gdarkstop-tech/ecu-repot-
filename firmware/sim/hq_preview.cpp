// Renders the colour (3.5" ILI9488, 480 x 320) screens with the firmware's own drawing code and
// game logic, to PPM files that render_hq.py turns into PNGs:
//
//   make hq      -> docs/media/hq/*.png and docs/media/hq_screens.png
//
// These are exact renders of what the firmware draws into its frame buffer. They are not photos
// of the physical screen (colours on a real panel differ slightly).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "chess.h"
#include "arcade.h"
#include "four.h"
#include "memory.h"
#include "pong.h"
#include "snake.h"
#include "ui_arcade.h"
#include "ui_games.h"
#include "ui_pad.h"
#include "xo.h"

using namespace games;

static std::string g_dir;
static std::vector<uint8_t> g_buf(ui::kW * ui::kH * 3);

static void save(const char* name) {
  std::string path = g_dir + "/" + name + ".ppm";
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) {
    fprintf(stderr, "cannot write %s\n", path.c_str());
    return;
  }
  fprintf(f, "P6 %d %d 255\n", ui::kW, ui::kH);
  fwrite(g_buf.data(), 1, g_buf.size(), f);
  fclose(f);
  printf("  %s\n", path.c_str());
}

static void playSan(chess::ChessGame& g, const char* const* moves, int n) {
  for (int i = 0; i < n; i++) {
    chess::Move list[chess::kMaxMoves];
    int k = g.pos().legalMoves(list);
    bool ok = false;
    for (int j = 0; j < k && !ok; j++) {
      char s[8];
      chess::toSan(g.pos(), list[j], s, sizeof(s));
      if (strcmp(s, moves[i]) == 0) ok = g.play(list[j]);
    }
    if (!ok) fprintf(stderr, "move %s not legal\n", moves[i]);
  }
}

int main(int argc, char** argv) {
  g_dir = argc > 1 ? argv[1] : ".";
  gfx::Canvas c(g_buf.data(), ui::kW, ui::kH);
  ui::PlayerInfo vsBmo;
  vsBmo.vsBmo = true;
  vsBmo.level = Difficulty::Medium;

  // ---- menu
  ui::drawGameMenu(c, ui::kGames, ui::kGameCount, 0);
  save("01_menu");

  // ---- XO
  Xo xo;
  xo.reset();
  xo.scoreX = 2, xo.scoreO = 1, xo.draws = 1;
  xo.play(4), xo.play(0), xo.play(2), xo.play(6);
  xo.setCursor(3);
  ui::drawXo(c, xo, vsBmo);
  save("02_xo_play");
  xo.play(3);  // O to move... BMO blocks? Make X win for the picture:
  xo.reset();
  xo.play(0), xo.play(4), xo.play(1), xo.play(8), xo.play(2);
  ui::drawXo(c, xo, vsBmo);
  save("03_xo_win");

  // ---- chess
  chess::ChessGame cg;
  cg.newGame();
  const char* opening[] = {"e4", "e5", "Nf3", "Nc6", "Bc4", "Bc5", "c3", "Nf6", "d4", "exd4", "cxd4", "Bb4+"};
  playSan(cg, opening, 12);
  ui::ChessUi cu;
  cu.selected = chess::squareOf(1, 0);  // b1 knight: blocks the check
  cu.cursor = chess::squareOf(2, 2);
  ui::drawChess(c, cg, cu, vsBmo);
  save("04_chess_play");

  chess::ChessGame mate;
  mate.newGame();
  const char* scholar[] = {"e4", "e5", "Qh5", "Nc6", "Bc4", "Nf6", "Qxf7#"};
  playSan(mate, scholar, 7);
  ui::ChessUi none;
  ui::drawChess(c, mate, none, vsBmo);
  save("05_chess_mate");

  chess::ChessGame promo;
  promo.newGame();
  const char* race[] = {"a4", "b5", "axb5", "a6", "bxa6", "Bb7", "axb7", "Nc6"};
  playSan(promo, race, 8);
  ui::ChessUi pu;
  pu.selected = chess::squareOf(1, 6);
  pu.promoting = true;
  pu.promoChoice = 0;
  ui::PlayerInfo twoPlayers;
  twoPlayers.vsBmo = false;
  twoPlayers.name1 = "Omar";
  twoPlayers.name2 = "Lina";
  ui::drawChess(c, promo, pu, twoPlayers);
  save("06_chess_promotion");

  // ---- snake
  Snake sn;
  sn.reset(14, 14, 7);
  // A careful autopilot (preview only): head for the food, never into a wall or the body.
  auto safe = [&](Snake::Dir d) {
    Snake::Cell h = sn.segment(0);
    if (d == Snake::Dir::Up) h.y--;
    if (d == Snake::Dir::Down) h.y++;
    if (d == Snake::Dir::Left) h.x--;
    if (d == Snake::Dir::Right) h.x++;
    if (h.x < 0 || h.y < 0 || h.x >= sn.width() || h.y >= sn.height()) return -1;
    for (int i = 0; i < sn.length() - 1; i++)
      if (sn.segment(i) == h) return -1;
    Snake::Cell f = sn.food();
    return 100 - (abs(f.x - h.x) + abs(f.y - h.y));
  };
  while (!sn.over() && sn.length() < 12) {
    Snake::Dir best = sn.dir();
    int bestScore = -2;
    for (int d = 0; d < 4; d++) {
      int s = safe((Snake::Dir)d);
      if (s > bestScore) bestScore = s, best = (Snake::Dir)d;
    }
    sn.turn(best);
    sn.update(sn.stepMs());
  }
  sn.best = 180;
  ui::drawSnake(c, sn);
  save("07_snake_play");
  for (int step = 0; step < 400 && !sn.over(); step++) {
    sn.turn(Snake::Dir::Up);
    sn.update(sn.stepMs());
  }
  ui::drawSnake(c, sn);
  save("08_snake_over");

  // ---- pong
  Pong pg;
  pg.reset(true, Difficulty::Medium, 3);
  pg.serve();
  for (int t = 0; t < 2600; t += 16) pg.update(16, (pg.ballY() > pg.paddleY(0)) ? 0.9f : -0.9f, 0);
  ui::drawPong(c, pg, vsBmo);
  save("09_pong_play");

  // ---- game setup (before a game: solo or with a friend, BMO's level)
  ui::SetupView sv{"Tic-Tac-Toe", "Classic XO game", ui::kIconXo, ui::pal::purple, 0, Difficulty::Medium};
  ui::drawGameSetup(c, sv);
  save("01b_setup_xo");

  // ---- four in a row
  Four four;
  four.reset(Four::Yellow);
  four.winsYellow = 2, four.winsRed = 1;
  const int cols[] = {3, 3, 2, 4, 4, 2, 5, 1};
  for (int col : cols) four.drop(col);
  four.cursor = 1;
  ui::drawFour(c, four, vsBmo);
  save("11_four_play");
  four.reset(Four::Yellow);
  const int win[] = {0, 1, 1, 2, 2, 3, 2, 3, 3, 6, 3};  // yellow climbs a diagonal 0..3
  for (int col : win) four.drop(col);
  ui::drawFour(c, four, vsBmo, 0);
  save("12_four_win");

  // ---- memory match
  Memory mem;
  mem.reset(1, 5);
  // find two pairs and leave one wrong pair open
  int found = 0;
  for (int a2 = 0; a2 < Memory::kCards && found < 2; a2++)
    for (int b2 = a2 + 1; b2 < Memory::kCards && found < 2; b2++)
      if (!mem.matched(a2) && !mem.matched(b2) && mem.face(a2) == mem.face(b2)) {
        mem.flip(a2), mem.update(300), mem.flip(b2), mem.update(500);
        found++;
      }
  for (int i = 0; i < 4; i++) mem.update(10000), mem.flip(i), mem.update(200);  // a few misses
  mem.update(2000);
  int open1 = -1, open2 = -1;
  for (int i = 0; i < Memory::kCards && open2 < 0; i++)
    if (!mem.matched(i)) {
      if (open1 < 0) open1 = i;
      else if (mem.face(i) != mem.face(open1)) open2 = i;
    }
  mem.flip(open1), mem.flip(open2);
  mem.cursor = open2;
  ui::drawMemory(c, mem);
  save("13_memory_play");

  // ---- controller check
  ui::PadView pv;
  pv.connected[0] = true;
  pv.battery[0] = 80;
  pv.rssi[0] = -58;
  pv.state.connected = true;
  pv.state.lx = -0.55f, pv.state.ly = 0.7f, pv.state.rx = 0.2f, pv.state.ry = -0.1f;
  pv.state.lt = 0.25f, pv.state.rt = 0.8f;
  pv.state.buttons = robot::kPadA | robot::kPadRB | robot::kPadUp;
  pv.rate = 62;
  pv.maxGapMs = 34;
  pv.wheels.left = 0.31f, pv.wheels.right = 0.62f;
  pv.safety = "driving (simulated)";
  pv.range = "clear";
  pv.rangeMm = 742;
  ui::drawPadScreen(c, pv);
  save("10_controller");
  // ---- the arcade itself, driven by scripted controller input (what the robot runs)
  static Arcade arc;
  arc.begin(7);
  auto pad = [](uint32_t pressed) {
    PadIn p;
    p.connected = true;
    p.pressed = pressed;
    p.held = pressed;
    return p;
  };
  int animFrame = 0;
  auto frame = [&](uint32_t btn, int frames, bool record) {
    for (int i = 0; i < frames; i++) {
      arc.update(40, pad(i == 0 ? btn : 0), PadIn());
      if (record) {
        ui::drawArcade(c, arc);
        char name[32];
        snprintf(name, sizeof(name), "anim_%03d", animFrame++);
        save(name);
      }
    }
  };
  ui::drawArcade(c, arc);
  save("20_arcade_menu_page1");
  frame(kBtnX, 1, false);
  frame(kBtnRight, 1, false);
  ui::drawArcade(c, arc);
  save("21_arcade_menu_page2");
  frame(kBtnX, 1, false);
  frame(kBtnY, 1, false);
  ui::drawArcade(c, arc);
  save("24_arcade_stats");
  frame(kBtnB, 1, false);
  // recorded session: walk the menu, open Snake, start, play a little
  arc.begin(7);
  frame(0, 4, true);
  frame(kBtnRight, 4, true);
  frame(kBtnRight, 4, true);
  frame(kBtnA, 6, true);   // Snake setup
  frame(kBtnA, 4, true);   // start
  const uint32_t steer[] = {kBtnDown, kBtnRight, kBtnUp, kBtnRight, kBtnDown};
  for (uint32_t s : steer) frame(s, 8, true);
  frame(kBtnMenu, 6, true);  // pause menu
  ui::drawArcade(c, arc);
  save("23_arcade_pause");
  frame(kBtnB, 2, false);
  arc.begin(7);
  frame(kBtnRight, 1, false);
  frame(kBtnA, 1, false);
  ui::drawArcade(c, arc);
  save("22_arcade_setup_xo");
  return 0;
}
