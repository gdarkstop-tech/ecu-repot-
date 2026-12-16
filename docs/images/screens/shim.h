// PC stand-in for the parts of Arduino + LovyanGFX that the BMO drawing code uses.
// Every draw call becomes an SVG shape in 480 x 320 screen coordinates.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

// ---------------------------------------------------------------- Arduino bits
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
  String(const std::string& c) : s(c) {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  unsigned length() const { return (unsigned)s.size(); }
  const char* c_str() const { return s.c_str(); }
  char operator[](unsigned i) const { return s[i]; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator!=(const String& o) const { return s != o.s; }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String substring(unsigned a, unsigned b = 0xffffffff) const { return a >= s.size() ? String() : String(s.substr(a, b == 0xffffffff ? std::string::npos : b - a)); }
  void concat(const char* p, unsigned n) { s.append(p, n); }
};
static String operator+(const String& a, const String& b) { return String(a.s + b.s); }
static String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
static String operator+(const String& a, const char* b) { return String(a.s + b); }

class Preferences {
 public:
  bool begin(const char*, bool) { return false; }
  int getInt(const char*, int d) { return d; }
  void putInt(const char*, int) {}
  size_t getBytes(const char*, void*, size_t) { return 0; }
  size_t putBytes(const char*, const void*, size_t n) { return n; }
  void end() {}
};

// ---------------------------------------------------------------- fake screen
namespace fonts { static const int Font0 = 0; }
namespace lgfx {
class LovyanGFX {
 public:
  std::ostringstream out;
  uint16_t textColor = 0xffff;
  int textSize = 1, cx = 0, cy = 0;
  static uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
  static std::string hex(uint16_t c) {
    char buf[8];
    int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    snprintf(buf, sizeof buf, "#%02x%02x%02x", r * 255 / 31, g * 255 / 63, b * 255 / 31);
    return buf;
  }
  void reset() { out.str(""); }
  void fillScreen(uint16_t c) { fillRect(0, 0, 480, 320, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' fill='" << hex(c) << "'/>"; }
  void drawRect(int x, int y, int w, int h, uint16_t c) { out << "<rect x='" << x + .5 << "' y='" << y + .5 << "' width='" << w - 1 << "' height='" << h - 1 << "' fill='none' stroke='" << hex(c) << "'/>"; }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) { out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' rx='" << r << "' fill='" << hex(c) << "'/>"; }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) { out << "<rect x='" << x + .5 << "' y='" << y + .5 << "' width='" << w - 1 << "' height='" << h - 1 << "' rx='" << r << "' fill='none' stroke='" << hex(c) << "'/>"; }
  void fillCircle(int x, int y, int r, uint16_t c) { out << "<circle cx='" << x << "' cy='" << y << "' r='" << r + .5 << "' fill='" << hex(c) << "'/>"; }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) { out << "<polygon points='" << x0 << "," << y0 << " " << x1 << "," << y1 << " " << x2 << "," << y2 << "' fill='" << hex(c) << "'/>"; }
  void fillEllipse(int x, int y, int rx, int ry, uint16_t c) { out << "<ellipse cx='" << x << "' cy='" << y << "' rx='" << rx + .5 << "' ry='" << ry + .5 << "' fill='" << hex(c) << "'/>"; }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) { out << "<line x1='" << x0 << "' y1='" << y0 << "' x2='" << x1 << "' y2='" << y1 << "' stroke='" << hex(c) << "' stroke-width='1.5'/>"; }
  void setTextColor(uint16_t c) { textColor = c; }
  void setTextSize(int s) { textSize = s; }
  void setCursor(int x, int y) { cx = x; cy = y; }
  void setFont(const void*) {}
  void setTextWrap(bool) {}
  void text(const std::string& t) {
    std::string e;
    for (char ch : t) e += ch == '<' ? "&lt;" : ch == '&' ? "&amp;" : std::string(1, ch);
    out << "<text x='" << cx << "' y='" << cy + 7 * textSize << "' font-size='" << 9.6 * textSize << "' textLength='" << 6 * textSize * (int)t.size() - textSize
        << "' lengthAdjust='spacingAndGlyphs' font-family='DejaVu Sans Mono,monospace' font-weight='bold' fill='" << hex(textColor) << "'>" << e << "</text>";
    cx += 6 * textSize * (int)t.size();
  }
  void print(const String& t) { text(t.s); }
  void print(const char* t) { text(t); }
  void print(char c) { text(std::string(1, c)); }
  int textWidth(const String& t) { return 6 * textSize * (int)t.length(); }
  void drawString(const String& t, int x, int y) { cx = x; cy = y; text(t.s); }
};
}  // namespace lgfx

static lgfx::LovyanGFX tft;
static lgfx::LovyanGFX* G = &tft;
static bool screenReady = true;
static lgfx::LovyanGFX canvas;  // the off-screen copy (only used by the screen repair)
static bool canvasReady = false;

// The same colours and text helpers as Display.h
static uint16_t MINT, INK, SOFTINK, PINK, WHITE, BG, SOFT, YELLOW, RED, BLUE, GAMEMINT;
static void palette() {
  MINT = tft.color565(110, 215, 167); INK = tft.color565(20, 36, 40); SOFTINK = tft.color565(52, 104, 88);
  PINK = tft.color565(244, 141, 158); WHITE = tft.color565(250, 248, 230); BG = tft.color565(24, 45, 58);
  SOFT = tft.color565(54, 80, 96); YELLOW = tft.color565(255, 205, 81); RED = tft.color565(239, 94, 107);
  BLUE = tft.color565(105, 170, 246); GAMEMINT = tft.color565(105, 225, 177);
}
static void fillRows(uint16_t c) { tft.fillScreen(c); }  // the robot fills row by row; same picture
static void fillRowsAround(uint16_t c, int, int, int, int) { tft.fillScreen(c); }  // the board is painted over it
static void label(int x, int y, const String& text, int size = 2, uint16_t color = 0) {
  G->setTextSize(size); G->setTextColor(color ? color : WHITE); G->setCursor(x, y); G->print(text);
}
struct TextSlot {
  int16_t x = 0, y = 0; uint8_t size = 2; String shown; uint16_t color = 0;
  void place(int px, int py, int psize) { x = px; y = py; size = psize; }
  void erase(uint16_t bg) { if (shown.length()) label(x, y, shown, size, bg); shown = ""; }
  void set(const String& t, uint16_t c, uint16_t bg) { if (t == shown && c == color) return; erase(bg); shown = t; color = c; if (shown.length()) label(x, y, shown, size, color); }
  void redraw() { if (shown.length()) label(x, y, shown, size, color); }
};

// Controller types used by the games
struct PadState { int x = 0, y = 0, rx = 0, ry = 0; uint16_t buttons = 0; uint8_t hat = 0; uint32_t at = 0, reports = 0; bool valid = false; };
static constexpr uint16_t PA = 1, PB = 2, PX = 8, PY = 16, PLB = 64, PRB = 128, PVIEW = 1024, PMENU = 2048;
