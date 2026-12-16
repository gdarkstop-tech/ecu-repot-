// Checks the games' "send only what changed" drawing: every game is played for many frames with
// random input, drawn frame by frame the fast way (Games.h drawGame, only changes), and after
// every frame compared pixel by pixel with the whole game drawn from scratch
// (renderGameToCanvas). Any hole or trail left by the fast way shows up as a difference.
// Build: g++ -std=c++17 -O2 -Iinc -I../BMO game_draw_test.cpp -o game_draw_test
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static uint32_t fakeMillis = 100000;
static uint32_t millis() { return fakeMillis; }
static long random(long n) { return n > 0 ? std::rand() % n : 0; }
template <class T, class L, class H> static T constrain(T v, L lo, H hi) { return v < lo ? lo : (v > hi ? hi : v); }
using std::max;
using std::min;

class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  unsigned length() const { return (unsigned)s.size(); }
  const char* c_str() const { return s.c_str(); }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator!=(const String& o) const { return s != o.s; }
};
static String operator+(const String& a, const String& b) { String r; r.s = a.s + b.s; return r; }
static String operator+(const char* a, const String& b) { String r; r.s = std::string(a) + b.s; return r; }
static String operator+(const String& a, const char* b) { String r; r.s = a.s + b; return r; }

class Preferences {
 public:
  bool begin(const char*, bool) { return false; }
  int getInt(const char*, int d) { return d; }
  void putInt(const char*, int) {}
  size_t getBytes(const char*, void*, size_t) { return 0; }
  size_t putBytes(const char*, const void*, size_t n) { return n; }
  void end() {}
};

// A pixel buffer with the drawing calls the games use. Shapes only need to be consistent:
// erasing draws the same shape in the background colour.
namespace fonts { static const int Font0 = 0; }
// What the real screen costs (cost mode): at 1 MHz with this screen's guard bytes, every drawing
// window costs ~26 bytes (0.21 ms) before its pixels, and every pixel 3 bytes (24 us). The window
// counts follow how LovyanGFX splits each shape into rectangles and lines.
static long costWindows = 0, costPixels = 0;
static double costMs() { return costWindows * 0.208 + costPixels * 0.024; }
namespace lgfx {
class LovyanGFX {
 public:
  bool screen() const;
  void cost(long w, long p) { if (screen()) costWindows += w, costPixels += p; }
  std::vector<uint16_t> px = std::vector<uint16_t>(480 * 320, 0);
  uint16_t textColor = 0xffff;
  int textSize = 1, cx = 0, cy = 0;
  static uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
  void dot(int x, int y, uint16_t c) { if (x >= 0 && x < 480 && y >= 0 && y < 320) px[y * 480 + x] = c; }
  void fillScreen(uint16_t c) { cost(320, 480 * 320); std::fill(px.begin(), px.end(), c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { fillRectNoCost(x, y, w, h, c); cost(1, (long)std::max(w, 0) * std::max(h, 0)); }
  void fillRectNoCost(int x, int y, int w, int h, uint16_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) dot(i, j, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) {
    cost(4, 2L * (w + h));
    for (int i = x; i < x + w; i++) { dot(i, y, c); dot(i, y + h - 1, c); }
    for (int j = y; j < y + h; j++) { dot(x, j, c); dot(x + w - 1, j, c); }
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) { fillRectNoCost(x, y, w, h, c); cost(1 + 2 * r, (long)w * h); }
  void fillCircle(int x0, int y0, int r, uint16_t c) {
    cost(2 * r + 1, (long)(3.14 * r * r));
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r + r) dot(x0 + i, y0 + j, c);
  }
  void fillEllipse(int x0, int y0, int rx, int ry, uint16_t c) {
    cost(2 * ry + 1, (long)(3.14 * rx * ry));
    for (int j = -ry; j <= ry; j++) for (int i = -rx; i <= rx; i++) if ((long)i * i * ry * ry + (long)j * j * rx * rx <= (long)rx * rx * ry * ry) dot(x0 + i, y0 + j, c);
  }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    int minx = std::min({x0, x1, x2}), maxx = std::max({x0, x1, x2}), miny = std::min({y0, y1, y2}), maxy = std::max({y0, y1, y2});
    cost(maxy - miny + 1, (long)(maxx - minx + 1) * (maxy - miny + 1) / 2);
    auto e = [](int ax, int ay, int bx, int by, int px, int py) { return (long)(bx - ax) * (py - ay) - (long)(by - ay) * (px - ax); };
    for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
      long a = e(x0, y0, x1, y1, x, y), b = e(x1, y1, x2, y2, x, y), d = e(x2, y2, x0, y0, x, y);
      if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) dot(x, y, c);
    }
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    cost(std::min(abs(x1 - x0), abs(y1 - y0)) + 1, std::max(abs(x1 - x0), abs(y1 - y0)) + 1);
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
      dot(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void setTextColor(uint16_t c) { textColor = c; }
  void setTextSize(int s) { textSize = s; }
  void setCursor(int x, int y) { cx = x; cy = y; }
  void setFont(const void*) {}
  void text(const std::string& t) {  // each letter as a block, 6 x 8 per size step; a space draws nothing
    for (char ch : t) if (ch != ' ') cost(10, 17L * textSize * textSize);  // ~10 runs, ~17 lit dots a letter
    for (size_t k = 0; k < t.size(); k++) if (t[k] != ' ') fillRectNoCost(cx + 6 * textSize * (int)k, cy, 5 * textSize, 7 * textSize, textColor);
    cx += 6 * textSize * (int)t.size();
  }
  void print(const String& t) { text(t.s); }
  void print(char c) { text(std::string(1, c)); }
};
}  // namespace lgfx

static lgfx::LovyanGFX tft, canvas;
bool lgfx::LovyanGFX::screen() const { return this == &tft; }
static lgfx::LovyanGFX* G = &tft;
static bool screenReady = true, canvasReady = true;
static uint16_t MINT, INK, SOFTINK, PINK, WHITE, BG, SOFT, YELLOW, RED, BLUE, GAMEMINT;
static void fillRows(uint16_t c) { tft.fillScreen(c); }  // one window per row: 320, as on the robot
static void fillRowsAround(uint16_t c, int bx, int by, int bw, int bh) {  // as Display.h: row strips
  for (int y = 0; y < 320; y++) {
    if (y < by || y >= by + bh) { tft.fillRect(0, y, 480, 1, c); continue; }
    if (bx > 0) tft.fillRect(0, y, bx, 1, c);
    if (bx + bw < 480) tft.fillRect(bx + bw, y, 480 - bx - bw, 1, c);
  }
}
static void label(int x, int y, const String& text, int size = 2, uint16_t color = 0) {
  G->setTextSize(size); G->setTextColor(color ? color : WHITE); G->setCursor(x, y); G->print(text);
}
#include "TextSlot.h"  // the robot's own
struct PadState { int x = 0, y = 0, rx = 0, ry = 0; uint16_t buttons = 0; uint8_t hat = 0; uint32_t at = 0, reports = 0; bool valid = false; };
static constexpr uint16_t PA = 1, PB = 2, PX = 8, PY = 16, PLB = 64, PRB = 128, PVIEW = 1024, PMENU = 2048;

#include "Games.h"

static int failures = 0;

static void play(int g, int frames, unsigned seed) {
  std::srand(seed);
  resetGame(g, 1);
  drawGame();  // the first, full frame
  int bad = 0;
  for (int f = 0; f < frames; f++) {
    fakeMillis += 50;
    PadState p;
    p.valid = true;
    p.x = (int)random(65536) - 32768;
    p.y = (int)random(65536) - 32768;
    uint16_t pressed = random(4) == 0 ? PA : 0;
    int dx = (int)random(3) - 1, dy = dx ? 0 : (int)random(3) - 1;
    gameMove(dx, dy, pressed & PA);
    realGame(p, pressed);
    botMove();
    if (winner && random(10) == 0) resetGame(g, 1);
    gameDirty = true;  // draw every frame, so the screen shows the latest state (a game may change
    drawGame();        // between its own ticks; the robot then draws it on the next tick)
    if (!renderGameToCanvas()) continue;
    int diff = 0, fx = -1, fy = -1;
    for (int i = 0; i < 480 * 320; i++)
      if (tft.px[i] != canvas.px[i]) { if (!diff) { fx = i % 480; fy = i / 480; } diff++; }
    if (diff && bad++ < 3) printf("  %s frame %d: %d pixels differ, first at (%d,%d)\n", gameName(g), f, diff, fx, fy);
  }
  printf("%-12s: %d frames %s\n", gameName(g), frames, bad ? "FAIL" : "PASS");
  failures += bad ? 1 : 0;
}

// Cost mode: what drawing each game sends to the real screen, in milliseconds at 1 MHz.
static void cost(int g, int frames, unsigned seed) {
  std::srand(seed);
  costWindows = costPixels = 0;
  resetGame(g, 1);
  drawGame();
  double first = costMs(), total = 0, worst = 0;
  int slow = 0, drawn = 0;
  std::vector<double> all;
  for (int f = 0; f < frames; f++) {
    fakeMillis += 50;
    PadState p;
    p.valid = true;
    p.x = (int)random(65536) - 32768;
    p.y = (int)random(65536) - 32768;
    uint16_t pressed = random(6) == 0 ? PA : 0;
    int dx = (int)random(3) - 1, dy = dx ? 0 : (int)random(3) - 1;
    if (random(3)) dx = dy = 0;
    gameMove(dx, dy, pressed & PA);
    realGame(p, pressed);
    botMove();
    if (winner && random(40) == 0) gameMove(0, 0, true);  // A: play again, as on the robot
    costWindows = costPixels = 0;
    drawGame();
    double ms = costMs();
    if (ms > 0) drawn++, all.push_back(ms);
    total += ms;
    worst = std::max(worst, ms);
    slow += ms > 100;
  }
  std::sort(all.begin(), all.end());
  double p95 = all.empty() ? 0 : all[all.size() * 95 / 100];
  printf("%-12s start %6.0f ms | per drawn frame: avg %5.1f  p95 %6.1f  max %6.0f ms | %4d of %d frames over 100 ms\n", gameName(g),
         first, drawn ? total / drawn : 0, p95, worst, slow, frames);
}

int main(int argc, char** argv) {
  MINT = tft.color565(110, 215, 167); INK = tft.color565(20, 36, 40); SOFTINK = tft.color565(52, 104, 88);
  PINK = tft.color565(244, 141, 158); WHITE = tft.color565(250, 248, 230); BG = tft.color565(24, 45, 58);
  SOFT = tft.color565(54, 80, 96); YELLOW = tft.color565(255, 205, 81); RED = tft.color565(239, 94, 107);
  BLUE = tft.color565(105, 170, 246); GAMEMINT = tft.color565(105, 225, 177);
  if (argc > 1 && !strcmp(argv[1], "cost")) {
    for (int k = 0; k < GAME_COUNT; k++) cost(kGames[k], 3000, 17 + kGames[k]);
    return 0;
  }
  for (int k = 0; k < GAME_COUNT; k++)
    for (unsigned seed = 1; seed <= 12; seed++) play(kGames[k], 1500, seed * 7919 + kGames[k]);
  printf(failures ? "GAME DRAWING: %d runs FAILED\n" : "GAME DRAWING: all runs PASS\n", failures);
  return failures ? 1 : 0;
}
