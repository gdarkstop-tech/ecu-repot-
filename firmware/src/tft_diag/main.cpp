// tft_diag: physical test of the 3.5" ILI9488 (480 x 320, SPI) before anything else uses it.
//
//   pio run -e tft_diag -t upload        pio device monitor -e tft_diag
//
// Screens (robot button short press = next, long press = previous; or type in the monitor):
//   1-5  solid red, green, blue, white, black      (colour order / dead pixels / backlight)
//   6    colour bars and 64-step ramps             (colour accuracy, 18-bit depth)
//   7    orientation: corners, arrow, ticks        (rotation / mirroring)
//   8    text: Inter and Fredoka at every size
//   9    shapes: anti-aliased circles, rings, lines, gradients, glows
//   10   animation: full-frame vs partial redraw, frames per second
//   11-13  BMO screens: games menu pages 1 and 2, chess
//   14   SPI clock sweep 20 / 26.7 / 40 / 80 MHz   (speed and stability, look for noise)
//
// Monitor commands: n next, p previous, r rotation, b BGR/RGB, i inversion, s SPI clock,
// w save these settings (NVS "tft", read later by the robot), m memory, h help.
// Safety: motor/servo pins LOW and the amplifier off (boardSafeOutputs), no Wi-Fi, no audio.
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <new>

#include "arcade.h"
#include "board_pins.h"
#include "board_safety.h"
#include "chess.h"
#include "gfx_assets.h"
#include "gfx_canvas.h"
#include "hw_display.h"
#include "hw_tft.h"
#include "ili9488_cmds.h"
#include "ui_arcade.h"
#include "ui_games.h"

#ifndef TFT_DIAG_VERSION
#define TFT_DIAG_VERSION "0.2.0-tftdiag"
#endif

using namespace robot;
using gfx::Align;
using gfx::Canvas;
using gfx::Color;
using gfx::rgb;

namespace {

constexpr int kBandRows = 20;
constexpr uint32_t kSpeeds[] = {10000000, 20000000, 26666667, 40000000, 80000000};
constexpr int kSpeedCount = sizeof(kSpeeds) / sizeof(kSpeeds[0]);

Ili9488 g_tft;
TftConfig g_cfg;
Button g_button;
Preferences g_prefs;
uint8_t* g_band[2] = {nullptr, nullptr};  // DMA-capable, internal RAM
int g_cur = 0;
games::Arcade* g_arcade = nullptr;        // PSRAM
games::chess::ChessGame* g_chess = nullptr;  // PSRAM
int g_test = 0;
bool g_dirty = true;
uint32_t g_testSince = 0;

enum Test { kRed, kGreen, kBlue, kWhite, kBlack, kBars, kOrient, kText, kShapes, kAnim, kMenu1, kMenu2, kChess, kSweep,
            kTestCount };
const char* const kNames[kTestCount] = {"red", "green", "blue", "white", "black", "colour bars", "orientation", "text",
                                        "shapes", "animation", "menu page 1", "menu page 2", "chess", "spi sweep"};

struct Bench {
  uint32_t hz = 0, fillMs = 0, frameMs = 0;
};
Bench g_bench[kSpeedCount];
bool g_benchDone = false;

uint16_t W() { return g_tft.width(); }
uint16_t H() { return g_tft.height(); }
void slowProbe(const TftConfig& c);
bool startDisplay();
void reprobe();

void json(const char* fmt, ...) {
  char line[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  Serial.println(line);
}

void caption(Canvas& c, const char* text, Color fg) {
  c.text(gfx::kFontSmall, 8, H() - 8, text, fg);
}

// ---------------------------------------------------------------- the test screens
void drawSolid(Canvas& c, Color col, const char* name) {
  c.clear(col);
  char t[64];
  snprintf(t, sizeof(t), "%d/%d  %s  (button: next)", g_test + 1, kTestCount, name);
  bool light = col.r + col.g + col.b > 380;
  caption(c, t, light ? rgb(0x303030) : rgb(0xA0A0A0));
}

void drawBars(Canvas& c) {
  c.clear(rgb(0x000000));
  const Color bars[8] = {rgb(0xFFFFFF), rgb(0xFFFF00), rgb(0x00FFFF), rgb(0x00FF00),
                         rgb(0xFF00FF), rgb(0xFF0000), rgb(0x0000FF), rgb(0x000000)};
  float bw = W() / 8.0f;
  for (int i = 0; i < 8; i++) c.fillRect(i * bw, 0, bw + 1, 120, bars[i]);
  // 64-step ramps (the panel shows 6 bits per colour): steps must look even, no colour cast
  const char* names[4] = {"R", "G", "B", "grey"};
  for (int k = 0; k < 4; k++) {
    float y = 128 + k * 42;
    for (int s = 0; s < 64; s++) {
      uint8_t v = (uint8_t)(s * 255 / 63);
      Color col = k == 0 ? Color{v, 0, 0} : k == 1 ? Color{0, v, 0} : k == 2 ? Color{0, 0, v} : Color{v, v, v};
      c.fillRect(40 + s * (W() - 50) / 64.0f, y, (W() - 50) / 64.0f + 1, 36, col);
    }
    c.text(gfx::kFontSmall, 6, y + 24, names[k], rgb(0xC0C0C0));
  }
  caption(c, "6/14 colour bars: white yellow cyan green magenta red blue black", rgb(0xC0C0C0));
}

void drawOrientation(Canvas& c) {
  c.clear(rgb(0x101820));
  c.strokeRoundRect(0.5f, 0.5f, W() - 1, H() - 1, 0, 1, rgb(0xFFFFFF));  // 1-pixel border on the edge
  for (int x = 0; x < W(); x += 40) c.fillRect(x, 0, 1, x % 80 ? 6 : 12, rgb(0xFFD166));
  for (int y = 0; y < H(); y += 40) c.fillRect(0, y, y % 80 ? 6 : 12, 1, rgb(0xFFD166));
  c.text(gfx::kFontBody, 16, 34, "TOP-LEFT", rgb(0xFF6B6B));
  c.text(gfx::kFontBody, W() - 16, 34, "TOP-RIGHT", rgb(0x6BFF8E), Align::Right);
  c.text(gfx::kFontBody, 16, H() - 16, "BOTTOM-LEFT", rgb(0x4DD4F9));
  c.text(gfx::kFontBody, W() - 16, H() - 16, "BOTTOM-RIGHT", rgb(0xFFD166), Align::Right);
  float cx = W() / 2.0f, cy = H() / 2.0f;
  c.fillTriangle(cx, cy - 70, cx - 30, cy - 20, cx + 30, cy - 20, rgb(0xFFFFFF));
  c.fillRect(cx - 10, cy - 22, 20, 50, rgb(0xFFFFFF));
  c.text(gfx::kFontTitle, cx, cy + 66, "UP", rgb(0xFFFFFF), Align::Center);
  char t[64];
  snprintf(t, sizeof(t), "%u x %u  rotation %u  %s%s", W(), H(), g_tft.config().rotation,
           g_tft.config().bgr ? "BGR" : "RGB", g_tft.config().invert ? "  inverted" : "");
  c.text(gfx::kFontSmall, cx, cy + 92, t, rgb(0xA4CBC5), Align::Center);
}

void drawText(Canvas& c) {
  ui::background(c);
  c.text(gfx::kFontHuge, 20, 64, "BMO 0123", rgb(0xFFFFFF));
  c.text(gfx::kFontTitle, 20, 104, "Inter Bold 28: Hello, robot!", rgb(0x7AE7C7));
  c.text(gfx::kFontBody, 20, 136, "Inter SemiBold 19: The quick brown fox jumps.", rgb(0xF2FBF8));
  c.text(gfx::kFontSmall, 20, 160, "Inter 15: abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ", rgb(0xA4CBC5));
  c.text(gfx::kFontPlayBig, 20, 212, "Fredoka: Mini Games!", rgb(0xFFD166));
  c.text(gfx::kFontPlayMid, 20, 248, "Play solo  -  Play with friend", rgb(0x4DD4F9));
  c.text(gfx::kFontPlay, 20, 276, "A Select   B Back   X Page 2   Y Stats", rgb(0xFF8A98));
  caption(c, "8/14 text (Arabic text comes with the BMO interface, phase 2)", rgb(0x6C84AD));
}

void drawShapes(Canvas& c) {
  ui::background(c);
  c.glow(90, 100, 80, rgb(0xFF6B6B), 160);
  c.fillCircle(90, 100, 44, rgb(0xFF6B6B));
  c.strokeCircle(220, 100, 40, 10, rgb(0x4DD4F9));
  c.gradientRoundRect(300, 56, 150, 90, 22, rgb(0x7AE7C7), rgb(0x2EC4B6));
  for (int k = 0; k < 12; k++) {
    float a = k * 3.14159f / 12;
    c.line(90, 230, 90 + 70 * cosf(a), 230 - 70 * sinf(a), 2.5f, rgb(0xFFD166));
  }
  c.fillTriangle(200, 280, 260, 170, 320, 280, rgb(0xB39DFF));
  ui::disc(c, 380, 210, 30, true);
  ui::disc(c, 430, 250, 30, false);
  ui::markX(c, 400, 120, 34);
  caption(c, "9/14 shapes: edges must look smooth (no stair steps)", rgb(0x6C84AD));
}

// animation state
float g_ballX = 60, g_ballY = 80, g_vx = 3.1f, g_vy = 2.3f;
bool g_partial = false;
uint32_t g_frames = 0, g_fpsT0 = 0;
float g_fps = 0;

void drawAnim(Canvas& c) {
  c.verticalGradient(rgb(0x11284D), rgb(0x060F24));
  for (int i = 0; i < 6; i++) c.fillRoundRect(20 + i * 76, 250, 60, 40, 10, rgb(0x16335F));
  c.glow(g_ballX, g_ballY, 46, rgb(0x63C7B2), 140);
  c.fillCircle(g_ballX, g_ballY, 28, rgb(0x63C7B2));
  c.fillCircle(g_ballX - 9, g_ballY - 5, 3.5f, rgb(0x123B36));
  c.fillCircle(g_ballX + 9, g_ballY - 5, 3.5f, rgb(0x123B36));
  c.arc(g_ballX, g_ballY + 2, 9, 3, 0.4f, 2.7f, rgb(0x123B36));
  char t[64];
  snprintf(t, sizeof(t), "%s redraw: %.1f fps", g_partial ? "partial" : "full-frame", g_fps);
  c.fillRoundRect(12, 10, 230, 30, 10, rgb(0x0A1834));
  c.text(gfx::kFontBody, 22, 32, t, rgb(0xFFD166));
  caption(c, "10/14 animation (switches full / partial every 4 s)", rgb(0x6C84AD));
}

void drawSweepPattern(Canvas& c, uint32_t hz) {
  c.clear(rgb(0x000000));
  // fine detail: 1-pixel checker and thin lines show SPI errors as noise or shifted lines
  for (int y = 60; y < 140; y++)
    for (int x = 20; x < W() - 20; x++)
      if (((x + y) & 1) == 0) c.blend(x, y, rgb(0xFFFFFF), 255);
  for (int i = 0; i < 16; i++) c.fillRect(20 + i * 28, 160, 1, 80, rgb(0xFFFFFF));
  const Color bars[6] = {rgb(0xFF0000), rgb(0x00FF00), rgb(0x0000FF), rgb(0xFFFF00), rgb(0x00FFFF), rgb(0xFF00FF)};
  for (int i = 0; i < 6; i++) c.fillRect(20 + i * 73, 250, 73, 30, bars[i]);
  char t[64];
  snprintf(t, sizeof(t), "SPI %.1f MHz - look for noise or shifted lines", hz / 1e6f);
  c.text(gfx::kFontBody, 20, 40, t, rgb(0xFFD166));
}

void drawSweepResults(Canvas& c) {
  ui::background(c);
  c.text(gfx::kFontTitle, 20, 40, "SPI clock results", rgb(0xFFFFFF));
  c.text(gfx::kFontSmall, 20, 70, "clock        full-screen fill      drawn frame", rgb(0xA4CBC5));
  for (int i = 0; i < kSpeedCount; i++) {
    char t[80];
    snprintf(t, sizeof(t), "%5.1f MHz      %4lu ms (%4.1f fps)      %4lu ms", g_bench[i].hz / 1e6f,
             (unsigned long)g_bench[i].fillMs, g_bench[i].fillMs ? 1000.0f / g_bench[i].fillMs : 0,
             (unsigned long)g_bench[i].frameMs);
    c.text(gfx::kFontBody, 20, 104 + i * 32, t, rgb(0xF2FBF8));
  }
  char cur[96];
  snprintf(cur, sizeof(cur), "Now: %.1f MHz.  Type s to change, w to save the fastest clean one.",
           g_tft.speed() / 1e6f);
  c.text(gfx::kFontSmall, 20, 250, cur, rgb(0x7AE7C7));
  caption(c, "14/14 spi sweep (each clock was shown for 3 s)", rgb(0x6C84AD));
}

void drawTest(Canvas& c, int test) {
  switch (test) {
    case kRed: drawSolid(c, rgb(0xFF0000), "RED: must look pure red"); break;
    case kGreen: drawSolid(c, rgb(0x00FF00), "GREEN: must look pure green"); break;
    case kBlue: drawSolid(c, rgb(0x0000FF), "BLUE: must look pure blue"); break;
    case kWhite: drawSolid(c, rgb(0xFFFFFF), "WHITE: even, no tint, no dark spots"); break;
    case kBlack: drawSolid(c, rgb(0x000000), "BLACK: backlight bleed only"); break;
    case kBars: drawBars(c); break;
    case kOrient: drawOrientation(c); break;
    case kText: drawText(c); break;
    case kShapes: drawShapes(c); break;
    case kAnim: drawAnim(c); break;
    case kMenu1:
    case kMenu2: ui::drawArcade(c, *g_arcade); break;
    case kChess: {
      ui::ChessUi u;
      u.cursor = games::chess::squareOf(4, 3);
      ui::PlayerInfo who;
      ui::drawChess(c, *g_chess, u, who);
      break;
    }
    case kSweep: drawSweepResults(c); break;
  }
}

// Draws rows [y0, y1) band by band: the CPU draws one band while the DMA sends the previous one.
uint32_t g_renderUs = 0;
template <typename Draw>
uint32_t frame(Draw draw, int y0 = 0, int y1 = -1) {
  if (y1 < 0) y1 = H();
  uint32_t t0 = micros();
  g_renderUs = 0;
  for (int y = y0; y < y1; y += kBandRows) {
    int h = y + kBandRows > y1 ? y1 - y : kBandRows;
    uint8_t* buf = g_band[g_cur];
    Canvas c(buf, W(), H(), gfx::Rect{0, y, W(), h});
    uint32_t r0 = micros();
    draw(c);
    g_renderUs += micros() - r0;
    g_tft.pushRect(0, y, W(), h, buf);
    g_cur ^= 1;
  }
  g_tft.waitDone();
  return micros() - t0;
}

void enterTest(int t) {
  g_test = (t + kTestCount) % kTestCount;
  g_dirty = true;
  g_testSince = millis();
  if (g_test == kMenu1 || g_test == kMenu2) {
    g_arcade->begin(1);
    if (g_test == kMenu2) {
      games::PadIn x;
      x.connected = true;
      x.pressed = x.held = games::kBtnX;
      g_arcade->update(16, x, games::PadIn());
    }
  }
  json("{\"evt\":\"test\",\"n\":%d,\"name\":\"%s\"}", g_test + 1, kNames[g_test]);
}

void runSweep() {
  uint32_t keep = g_tft.config().hz;
  for (int i = 0; i < kSpeedCount; i++) {
    g_tft.setSpeed(kSpeeds[i]);
    uint32_t t0 = millis();
    g_tft.fill(0, 0, 0, g_band[0], (size_t)W() * kBandRows * 3);
    g_bench[i].hz = g_tft.speed();
    g_bench[i].fillMs = millis() - t0;
    uint32_t hz = g_tft.speed();
    g_bench[i].frameMs = frame([&](Canvas& c) { drawSweepPattern(c, hz); }) / 1000;
    json("{\"evt\":\"spi\",\"mhz\":%.2f,\"fill_ms\":%lu,\"frame_ms\":%lu,\"render_ms\":%lu}", hz / 1e6f,
         (unsigned long)g_bench[i].fillMs, (unsigned long)g_bench[i].frameMs, (unsigned long)(g_renderUs / 1000));
    delay(3000);  // look at the pattern at this clock
  }
  g_tft.setSpeed(keep);
  g_benchDone = true;
}

void memoryReport() {
  json("{\"evt\":\"memory\",\"internal_free\":%u,\"internal_min\":%u,\"internal_largest\":%u,\"dma_free\":%u,"
       "\"psram_free\":%u,\"band_buffers\":%u}",
       (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
       (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
       (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)(2 * (size_t)480 * kBandRows * 3));
}

void saveSettings() {
  g_prefs.begin("tft", false);
  g_prefs.putUInt("hz", g_tft.config().hz);
  g_prefs.putUChar("rot", g_tft.config().rotation);
  g_prefs.putBool("bgr", g_tft.config().bgr);
  g_prefs.putBool("inv", g_tft.config().invert);
  g_prefs.putUChar("cs", (uint8_t)g_tft.config().cs);
  g_prefs.end();
  json("{\"evt\":\"saved\",\"mhz\":%.2f,\"rotation\":%u,\"bgr\":%s,\"invert\":%s}", g_tft.config().hz / 1e6f,
       g_tft.config().rotation, g_tft.config().bgr ? "true" : "false", g_tft.config().invert ? "true" : "false");
}

void help() {
  Serial.println("tft_diag commands: n next, p previous, r rotation, b BGR/RGB, i inversion, s SPI clock, "
                 "w save, m memory, x slow test again, c CS on GPIO47/GPIO10, h help. "
                 "Robot button: short = next, long = previous.");
}

void handleKey(char k) {
  switch (k) {
    case 'n': enterTest(g_test + 1); break;
    case 'p': enterTest(g_test - 1); break;
    case 'r': {
      static const uint8_t order[4] = {1, 3, 0, 2};
      int i = 0;
      while (order[i] != g_tft.config().rotation && i < 3) i++;
      g_tft.setRotation(order[(i + 1) % 4]);
      g_dirty = true;
      json("{\"evt\":\"rotation\",\"value\":%u,\"size\":\"%ux%u\"}", g_tft.config().rotation, W(), H());
      break;
    }
    case 'b':
      g_tft.setBgr(!g_tft.config().bgr);
      g_dirty = true;
      json("{\"evt\":\"colour_order\",\"value\":\"%s\"}", g_tft.config().bgr ? "BGR" : "RGB");
      break;
    case 'i':
      g_tft.setInvert(!g_tft.config().invert);
      g_dirty = true;
      json("{\"evt\":\"inversion\",\"on\":%s}", g_tft.config().invert ? "true" : "false");
      break;
    case 's': {
      int i = 0;
      while (i < kSpeedCount && kSpeeds[i] < g_tft.config().hz) i++;
      g_tft.setSpeed(kSpeeds[(i + 1) % kSpeedCount]);
      g_dirty = true;
      json("{\"evt\":\"spi\",\"set_mhz\":%.2f}", g_tft.speed() / 1e6f);
      break;
    }
    case 'w': saveSettings(); break;
    case 'x': reprobe(); break;
    case 'c': {  // move CS between GPIO47 and GPIO10 (move the wire first)
      g_cfg = g_tft.config();
      g_tft.end();
      pinMode(g_cfg.cs, OUTPUT);
      digitalWrite(g_cfg.cs, HIGH);
      g_cfg.cs = g_cfg.cs == PIN_TFT_CS ? PIN_SD_CS : PIN_TFT_CS;
      json("{\"evt\":\"cs\",\"pin\":%d,\"note\":\"move the display CS wire to this GPIO\"}", g_cfg.cs);
      slowProbe(g_cfg);
      startDisplay();
      g_dirty = true;
      break;
    }
    case 'm': memoryReport(); break;
    case 'h': help(); break;
    default: break;
  }
}

// ---------------------------------------------------------------- white-screen diagnosis
// A restart loop shows as a flickering white screen (every reset also resets the display).
RTC_NOINIT_ATTR uint32_t g_bootMagic;
RTC_NOINIT_ATTR uint32_t g_bootCount;

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power_on";
    case ESP_RST_EXT: return "reset_pin";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT: return "interrupt_watchdog";
    case ESP_RST_TASK_WDT: return "task_watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep_sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    default: return "other";
  }
}

// Slow bit-by-bit SPI on plain GPIOs: no SPI hardware, no DMA, no clock limits. If THIS paints
// red / green / blue, the wiring and the panel are fine. With the display's SDO wired to GPIO13
// it also reads the panel's own status registers back (proof that it understood the setup).
namespace bb {
int cs, dc, rst, mosi, sck, miso;
inline void out(int pin, int v) { gpio_set_level((gpio_num_t)pin, v); }
void begin(const TftConfig& c) {
  cs = c.cs, dc = c.dc, rst = c.rst, mosi = c.mosi, sck = c.sck, miso = PIN_SPI_MISO;
  for (int pin : {cs, dc, rst, mosi, sck}) pinMode(pin, OUTPUT);
  out(cs, 1), out(sck, 0), out(dc, 1), out(rst, 1);
  pinMode(miso, INPUT_PULLDOWN);  // nothing connected reads 0x00, not random bits
}
void byteOut(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    out(mosi, (b >> i) & 1);
    out(sck, 1);
    out(sck, 0);
  }
}
uint32_t bitsIn(int n) {
  uint32_t v = 0;
  for (int i = 0; i < n; i++) {
    out(sck, 1);
    v = (v << 1) | (uint32_t)gpio_get_level((gpio_num_t)miso);
    out(sck, 0);
  }
  return v;
}
void cmd(uint8_t c, const uint8_t* d = nullptr, int n = 0) {
  out(cs, 0), out(dc, 0);
  byteOut(c);
  out(dc, 1);
  for (int i = 0; i < n; i++) byteOut(d[i]);
  out(cs, 1);
}
uint32_t read(uint8_t c, int bits, int dummyBits) {
  out(cs, 0), out(dc, 0);
  byteOut(c);
  out(dc, 1);
  if (dummyBits) bitsIn(dummyBits);
  uint32_t v = bitsIn(bits);
  out(cs, 1);
  return v;
}
void fill(uint8_t r, uint8_t g, uint8_t b, uint16_t w, uint16_t h) {
  uint8_t x[4], y[4];
  tft::rangeBytes(0, w - 1, x);
  tft::rangeBytes(0, h - 1, y);
  cmd(tft::kCASET, x, 4);
  cmd(tft::kPASET, y, 4);
  out(cs, 0), out(dc, 0);
  byteOut(tft::kRAMWR);
  out(dc, 1);
  for (uint32_t i = 0; i < (uint32_t)w * h; i++) byteOut(r), byteOut(g), byteOut(b);
  out(cs, 1);
}
}  // namespace bb

void slowProbe(const TftConfig& c) {
  bb::begin(c);
  bb::out(bb::rst, 0);
  delay(20);
  bb::out(bb::rst, 1);
  delay(150);
  uint32_t pmBefore = bb::read(0x0A, 8, 0);   // display power mode
  uint32_t id = bb::read(0x04, 24, 1);        // display ID (one dummy clock first)
  for (int i = 0; i < tft::kInitCount; i++) {
    const tft::InitStep& s = tft::kInit[i];
    bb::cmd(s.cmd, s.data, s.len);
    if (s.delayMs) delay(s.delayMs);
  }
  uint8_t mad = tft::madctl(c.rotation, c.bgr);
  bb::cmd(tft::kMADCTL, &mad, 1);
  bb::cmd(c.invert ? tft::kINVON : tft::kINVOFF);
  uint32_t pmAfter = bb::read(0x0A, 8, 0);    // 0x9C = booster on, awake, normal mode, display on
  uint32_t colmod = bb::read(0x0C, 8, 0);     // 0x66 = 18-bit colour as configured
  uint16_t w = tft::width(c.rotation), h = tft::height(c.rotation);
  json("{\"evt\":\"slow_test\",\"step\":\"painting red, green, blue (about 2 s each)\"}");
  const uint8_t cols[3][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
  uint32_t fillMs = 0;
  for (auto& col : cols) {
    uint32_t t0 = millis();
    bb::fill(col[0], col[1], col[2], w, h);
    fillMs = millis() - t0;
    delay(1200);
  }
  bool answers = pmAfter == 0x9C || colmod == 0x66 || colmod == 0x06;
  bool silent = pmBefore == 0 && pmAfter == 0 && colmod == 0 && id == 0;
  const char* verdict = answers ? "panel_answers: CS, DC, SCK, MOSI and SDO wiring is right and the setup was accepted"
                        : silent ? "no_reply: SDO is not on GPIO13 (fine) - judge by the colours you saw"
                                 : "unexpected_reply: check SDO and the touch pins (T_DO must not share the line)";
  json("{\"evt\":\"slow_test\",\"cs\":%d,\"power_mode_before\":\"0x%02X\",\"power_mode_after\":\"0x%02X\","
       "\"colmod\":\"0x%02X\",\"id\":\"0x%06X\",\"fill_ms\":%lu,\"verdict\":\"%s\"}",
       c.cs, (unsigned)pmBefore, (unsigned)pmAfter, (unsigned)colmod, (unsigned)id, (unsigned long)fillMs, verdict);
  json("{\"evt\":\"slow_test\",\"question\":\"Did the screen turn RED, then GREEN, then BLUE? If it stayed "
       "white: check the wiring (SDI not T_DIN, SCK not T_CLK), CS, power; type c to try CS on GPIO10\"}");
}

bool startDisplay() {
  uint32_t t0 = millis();
  bool ok = g_tft.begin(g_cfg);
  json("{\"evt\":\"tft\",\"ok\":%s,\"init_ms\":%lu,\"mhz\":%.2f,\"cs\":%d,\"rotation\":%u,\"bgr\":%s,"
       "\"invert\":%s,\"size\":\"%ux%u\"}",
       ok ? "true" : "false", (unsigned long)(millis() - t0), g_tft.speed() / 1e6f, g_cfg.cs, g_cfg.rotation,
       g_cfg.bgr ? "true" : "false", g_cfg.invert ? "true" : "false", W(), H());
  return ok;
}

// Runs the slow test again on free pins, then restarts the fast driver.
void reprobe() {
  g_cfg = g_tft.config();
  g_tft.end();
  slowProbe(g_cfg);
  startDisplay();
  g_dirty = true;
}

}  // namespace

void setup() {
  boardSafeOutputs();  // motors/servo LOW, amplifier off, TFT deselected: before anything else
  Serial.begin(115200);
  delay(1200);
  json("{\"evt\":\"boot\",\"fw\":\"%s\",\"pins\":{\"cs\":%d,\"dc\":%d,\"rst\":%d,\"mosi\":%d,\"sck\":%d},"
       "\"actuators\":\"held_low\"}",
       TFT_DIAG_VERSION, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST, PIN_TFT_MOSI, PIN_TFT_SCK);
  g_button.begin(PIN_MUTE_BUTTON);
  for (int i = 0; i < 2; i++)
    g_band[i] = (uint8_t*)heap_caps_malloc((size_t)480 * kBandRows * 3, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  void* a = heap_caps_malloc(sizeof(games::Arcade), MALLOC_CAP_SPIRAM);
  void* ch = heap_caps_malloc(sizeof(games::chess::ChessGame), MALLOC_CAP_SPIRAM);
  if (!g_band[0] || !g_band[1] || !a || !ch) {
    json("{\"evt\":\"error\",\"what\":\"memory\"}");
    return;
  }
  g_arcade = new (a) games::Arcade();
  g_chess = new (ch) games::chess::ChessGame();
  g_chess->newGame();
  g_chess->play(games::chess::squareOf(4, 1), games::chess::squareOf(4, 3));
  g_chess->play(games::chess::squareOf(4, 6), games::chess::squareOf(4, 4));

  if (g_bootMagic != 0xB0071ADu) g_bootMagic = 0xB0071ADu, g_bootCount = 0;
  g_bootCount++;
  json("{\"evt\":\"boot_info\",\"reset\":\"%s\",\"boot_count\":%lu,\"hint\":\"%s\"}", resetReason(),
       (unsigned long)g_bootCount,
       esp_reset_reason() == ESP_RST_BROWNOUT ? "power dips: try another USB cable/port, or the display VCC on 5V"
       : g_bootCount > 3 ? "restarting again and again: read the lines above each restart"
                         : "ok");
  TftConfig& cfg = g_cfg;
  cfg.dc = PIN_TFT_DC, cfg.rst = PIN_TFT_RST, cfg.mosi = PIN_TFT_MOSI, cfg.sck = PIN_TFT_SCK;
  g_prefs.begin("tft", true);  // settings saved earlier with 'w' (defaults: 10 MHz, landscape, BGR)
  cfg.cs = g_prefs.getUChar("cs", PIN_TFT_CS);
  if (cfg.cs != PIN_TFT_CS && cfg.cs != PIN_SD_CS) cfg.cs = PIN_TFT_CS;
  cfg.hz = g_prefs.getUInt("hz", 10000000);  // safe first clock for jumper wires
  cfg.rotation = g_prefs.getUChar("rot", 1);
  cfg.bgr = g_prefs.getBool("bgr", true);
  cfg.invert = g_prefs.getBool("inv", false);
  g_prefs.end();
  pinMode(PIN_SD_CS, OUTPUT);  // the spare chip select stays inactive too
  digitalWrite(PIN_SD_CS, HIGH);
  slowProbe(cfg);   // 1) slow GPIO test: colours + read-back
  startDisplay();   // 2) the real driver (SPI hardware + DMA)
  memoryReport();
  help();
  enterTest(0);
}

void loop() {
  if (!g_band[0]) {
    delay(1000);
    return;
  }
  uint32_t now = millis();
  while (Serial.available()) handleKey((char)Serial.read());
  switch (g_button.poll(now)) {
    case Button::Event::Short: enterTest(g_test + 1); break;
    case Button::Event::Long: enterTest(g_test - 1); break;
    default: break;
  }

  if (g_test == kSweep && g_dirty && !g_benchDone) runSweep();

  if (g_test == kAnim) {  // live: move, redraw, count frames
    float ox = g_ballX, oy = g_ballY;
    g_ballX += g_vx, g_ballY += g_vy;
    if (g_ballX < 40 || g_ballX > W() - 40) g_vx = -g_vx;
    if (g_ballY < 80 || g_ballY > H() - 110) g_vy = -g_vy;
    g_partial = ((now - g_testSince) / 4000) % 2 == 1;
    uint32_t us;
    if (g_partial && !g_dirty) {  // only the rows the ball left and entered, plus the fps label
      int top = (int)((oy < g_ballY ? oy : g_ballY) - 50), bot = (int)((oy > g_ballY ? oy : g_ballY) + 50);
      top = top < 0 ? 0 : top / kBandRows * kBandRows;
      bot = bot > H() ? H() : bot;
      us = frame([](Canvas& c) { drawAnim(c); }, top, bot);
      frame([](Canvas& c) { drawAnim(c); }, 0, 40);
    } else {
      us = frame([](Canvas& c) { drawAnim(c); });
    }
    (void)ox;
    g_dirty = false;
    g_frames++;
    if (now - g_fpsT0 >= 1000) {
      g_fps = g_frames * 1000.0f / (now - g_fpsT0);
      json("{\"evt\":\"anim\",\"mode\":\"%s\",\"fps\":%.1f,\"last_frame_ms\":%.1f,\"render_ms\":%.1f}",
           g_partial ? "partial" : "full", g_fps, us / 1000.0f, g_renderUs / 1000.0f);
      g_frames = 0;
      g_fpsT0 = now;
    }
    return;
  }
  if (g_dirty) {
    g_dirty = false;
    int t = g_test;
    uint32_t us = frame([t](Canvas& c) { drawTest(c, t); });
    json("{\"evt\":\"frame\",\"test\":\"%s\",\"total_ms\":%.1f,\"render_ms\":%.1f}", kNames[g_test], us / 1000.0f,
         g_renderUs / 1000.0f);
  }
  delay(5);
}
