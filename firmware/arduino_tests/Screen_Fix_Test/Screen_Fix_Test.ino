// Screen fix test 1.0 - ILI9488 (confirmed by its ID), self-checking, then the face.
// ESP32-S3 N16R8, Arduino IDE + LovyanGFX. Keep the SDO (MISO) -> GPIO13 wire connected.
//
// What the read-back test proved:
//   * ID 04h = 2A403300 -> with the chip's 1 dummy bit that is 548066 = ILI9488;
//   * settings written to the screen read back exactly (wiring and signal are fine);
//   * colour format 18-bit (3 bytes per pixel);
//   * power mode 08 = ASLEEP and DISPLAY OFF -> on this screen that looks like plain white.
// So this sketch: starts the ILI9488 driver, reads the power mode and wakes the screen again if
// needed, checks with read-back that small drawing areas land where they are written, shows
// 5 squares, draws the face, then keeps reporting the power mode for 20 seconds.
// It sets every drawing area itself (no LovyanGFX shapes), so nothing is cached or guessed.
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ---------------- settings ----------------
#define SPI_MHZ 1     // the speed that drew correct shapes with the ILI9488 driver
#define ORIENT 0      // 0 = A8 (expected upright). Squares in the wrong corners? try 1, then 2, then 3
#define STRIP_ROWS 10
const uint8_t kMadctl[4] = {0xA8, 0x68, 0xE8, 0x28};  // landscape orientation bytes, BGR order

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9488 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto b = _bus.config();
      b.spi_host = SPI2_HOST;
      b.spi_mode = 0;
      b.freq_write = SPI_MHZ * 1000000;
      b.freq_read = 1000000;
      b.spi_3wire = false;
      b.use_lock = true;
      b.dma_channel = SPI_DMA_CH_AUTO;
      b.pin_sclk = 12;  // SCK
      b.pin_mosi = 11;  // SDI / MOSI
      b.pin_miso = 13;  // SDO / MISO
      b.pin_dc = 2;     // DC / RS
      _bus.config(b);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs = 47;
      c.pin_rst = 1;
      c.pin_busy = -1;
      c.panel_width = 320;
      c.panel_height = 480;
      c.memory_width = 320;
      c.memory_height = 480;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits = 0;
      c.readable = true;
      c.invert = false;
      c.rgb_order = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      _panel.config(c);
    }
    setPanel(&_panel);
  }
};

LGFX tft;

// ===== face renderer (plain C++, no Arduino calls) =====
// Draws the face into one row of 480 RGB pixels (3 bytes each). Shapes are signed distance
// fields, so every edge is anti-aliased (smooth, not pixelated).

const int kW = 480, kH = 320;

struct Rgb {
  float r, g, b;
};

// Colours (0..255). Change them here to restyle the face.
const Rgb kBgTop = {152, 234, 198};     // mint green at the top
const Rgb kBgBottom = {92, 204, 158};   // deeper green at the bottom
const Rgb kInk = {22, 32, 40};          // eyes and mouth (near black)
const Rgb kShine = {255, 255, 255};     // eye highlights
const Rgb kCheek = {255, 118, 146};     // cheeks

// Layout (pixels, landscape 480 x 320).
const float kEyeDX = 92, kEyeY = 128;           // eyes: centre +-92 px, 128 px from the top
const float kEyeHalfW = 32, kEyeHalfH = 48;     // eye size 64 x 96, fully rounded ends
const float kShineR = 12, kShineSmallR = 6;     // highlight radii
const float kCheekDX = 150, kCheekY = 204, kCheekRX = 34, kCheekRY = 18, kCheekAlpha = 0.72f;
const float kMouthCY = 176, kMouthR = 66, kMouthHalfAngle = 0.96f, kMouthThick = 14;  // ~55 degrees

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float edge(float d) { return clampf(0.5f - d, 0.f, 1.f); }  // 1-pixel anti-aliasing
static inline float softEdge(float d, float feather) { return clampf(0.5f - d / feather, 0.f, 1.f); }
static inline void mix(Rgb& c, const Rgb& s, float a) {
  c.r += (s.r - c.r) * a, c.g += (s.g - c.g) * a, c.b += (s.b - c.b) * a;
}

static float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float inside = fminf(fmaxf(qx, qy), 0.f);
  return sqrtf(ox * ox + oy * oy) + inside - r;
}

static float sdCircle(float px, float py, float cx, float cy, float r) {
  float dx = px - cx, dy = py - cy;
  return sqrtf(dx * dx + dy * dy) - r;
}

static float sdEllipse(float px, float py, float cx, float cy, float rx, float ry) {  // approximate
  float dx = (px - cx) / rx, dy = (py - cy) / ry;
  return (sqrtf(dx * dx + dy * dy) - 1.f) * fminf(rx, ry);
}

// Smile: a thick arc below (cx, cy), opening upwards, with round ends.
static float sdSmile(float px, float py, float cx, float cy, float R, float halfAngle, float thick) {
  float vx = px - cx, vy = py - cy, len = sqrtf(vx * vx + vy * vy);
  float s = sinf(halfAngle), c = cosf(halfAngle);
  if (vy > 0 && vy >= len * c) return fabsf(len - R) - thick * 0.5f;  // inside the arc's angle
  float ex = fabsf(vx) - R * s, ey = vy - R * c;                     // nearest round end
  return sqrtf(ex * ex + ey * ey) - thick * 0.5f;
}

Rgb facePixel(float x, float y) {
  // background: vertical gradient + soft darkening towards the corners
  float t = y / (kH - 1);
  Rgb c = {kBgTop.r + (kBgBottom.r - kBgTop.r) * t, kBgTop.g + (kBgBottom.g - kBgTop.g) * t,
           kBgTop.b + (kBgBottom.b - kBgTop.b) * t};
  float nx = (x - kW * 0.5f) / (kW * 0.5f), ny = (y - kH * 0.5f) / (kH * 0.5f);
  float shade = 1.f - 0.07f * (nx * nx + ny * ny);
  c.r *= shade, c.g *= shade, c.b *= shade;

  const float mx = kW * 0.5f;
  // cheeks (soft)
  if (y > kCheekY - kCheekRY - 8 && y < kCheekY + kCheekRY + 8) {
    for (int side = -1; side <= 1; side += 2) {
      float cx = mx + side * kCheekDX;
      if (fabsf(x - cx) < kCheekRX + 8) mix(c, kCheek, kCheekAlpha * softEdge(sdEllipse(x, y, cx, kCheekY, kCheekRX, kCheekRY), 8.f));
    }
  }
  // eyes + highlights
  if (y > kEyeY - kEyeHalfH - 2 && y < kEyeY + kEyeHalfH + 2) {
    for (int side = -1; side <= 1; side += 2) {
      float ex = mx + side * kEyeDX;
      if (fabsf(x - ex) > kEyeHalfW + 2) continue;
      mix(c, kInk, edge(sdRoundRect(x, y, ex, kEyeY, kEyeHalfW, kEyeHalfH, kEyeHalfW)));
      mix(c, kShine, edge(sdCircle(x, y, ex + 11, kEyeY - 24, kShineR)));
      mix(c, kShine, 0.9f * edge(sdCircle(x, y, ex - 12, kEyeY + 22, kShineSmallR)));
    }
  }
  // smile
  if (y > kMouthCY && y < kMouthCY + kMouthR + kMouthThick && fabsf(x - mx) < kMouthR + kMouthThick)
    mix(c, kInk, edge(sdSmile(x, y, mx, kMouthCY, kMouthR, kMouthHalfAngle, kMouthThick)));
  return c;
}

// Fills one screen row (row index as sent to the panel) with 480 pixels of 3 bytes each.
// turn180 / mirror flip the picture in software, so it works the same on any panel chip.
void renderFaceRow(int row, uint8_t* out, bool turn180, bool mirror) {
  for (int col = 0; col < kW; col++) {
    int x = col, y = row;
    if (turn180) x = kW - 1 - x, y = kH - 1 - y;
    if (mirror) x = kW - 1 - x;
    Rgb c = facePixel(x + 0.5f, y + 0.5f);
    out[col * 3 + 0] = (uint8_t)clampf(c.r + 0.5f, 0.f, 255.f);
    out[col * 3 + 1] = (uint8_t)clampf(c.g + 0.5f, 0.f, 255.f);
    out[col * 3 + 2] = (uint8_t)clampf(c.b + 0.5f, 0.f, 255.f);
  }
}
// ===== end of face renderer =====

// ---------------- raw commands and reads (through LovyanGFX's SPI bus) ----------------

void cmd(uint8_t c, const uint8_t* d = nullptr, int n = 0) {
  tft.startWrite();
  tft.writeCommand(c);
  for (int i = 0; i < n; i++) tft.writeData(d[i]);
  tft.endWrite();
}

void cmd1(uint8_t c, uint8_t v) { cmd(c, &v, 1); }

// 4 bytes read after command c, first byte in the top 8 bits. A NOP goes first: in the read-back
// test, reads that followed a write answered reliably.
uint32_t rd(uint8_t c) {
  cmd(0x00);
  uint32_t v = tft.getPanel()->readCommand(c, 0, 4);
  return ((v & 0xFF) << 24) | (((v >> 8) & 0xFF) << 16) | (((v >> 16) & 0xFF) << 8) | ((v >> 24) & 0xFF);
}

bool hasCode(uint32_t v, uint32_t code, int bits) {
  uint32_t mask = bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1);
  for (int s = 0; s + bits <= 32; s++)
    if (((v >> s) & mask) == code) return true;
  return false;
}

void setArea(int x, int y, int w, int h) {
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t xs[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ys[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  cmd(0x2A, xs, 4);
  cmd(0x2B, ys, 4);
}

// Solid block, sent in strips of at most STRIP_ROWS rows (each strip has its own area).
void block(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  static lgfx::rgb888_t line[kW];
  for (int i = 0; i < w; i++) line[i] = lgfx::rgb888_t(r, g, b);
  for (int yy = y; yy < y + h; yy += STRIP_ROWS) {
    int rows = (y + h - yy) < STRIP_ROWS ? (y + h - yy) : STRIP_ROWS;
    setArea(x, yy, w, rows);
    tft.startWrite();
    tft.writeCommand(0x2C);
    for (int j = 0; j < rows; j++) tft.writePixels(line, w);
    tft.endWrite();
  }
}

// Reads one pixel back and checks it (the reply is a dummy byte, then R, G, B).
bool pixelIs(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint32_t& raw) {
  setArea(x, y, 1, 1);
  raw = rd(0x2E);
  return hasCode(raw, ((uint32_t)r << 16) | ((uint32_t)g << 8) | b, 24);
}

uint8_t powerMode() { return (uint8_t)(rd(0x0A) >> 24); }

// ---------------- stages ----------------

void wakeIfNeeded() {
  uint8_t pm = powerMode();
  Serial.printf("2. power mode after start-up: %02X (%s)\n", pm, pm == 0x9C ? "awake, display on" : "NOT awake");
  for (int attempt = 1; attempt <= 3 && pm != 0x9C; attempt++) {
    cmd(0x11);  // sleep out
    delay(150);
    cmd(0x29);  // display on
    delay(50);
    pm = powerMode();
    Serial.printf("   wake-up try %d: power mode %02X (%s)\n", attempt, pm, pm == 0x9C ? "awake, display on" : "still not awake");
  }
}

bool areaCheck() {
  block(0, 0, 8, 8, 0, 0, 252);       // blue in the corner
  block(100, 60, 8, 8, 252, 0, 0);    // red
  block(300, 200, 8, 8, 0, 252, 0);   // green
  uint32_t a, b, c;
  bool okBlue = pixelIs(3, 3, 0, 0, 252, a);
  bool okRed = pixelIs(103, 63, 252, 0, 0, b);
  bool okGreen = pixelIs(303, 203, 0, 252, 0, c);
  Serial.printf("4. read back: corner %08lX (%s), (103,63) %08lX (%s), (303,203) %08lX (%s)\n", (unsigned long)a,
                okBlue ? "blue OK" : "not blue", (unsigned long)b, okRed ? "red OK" : "not red", (unsigned long)c,
                okGreen ? "green OK" : "not green");
  bool ok = okBlue && okRed && okGreen;
  Serial.printf("   => small drawing areas %s\n", ok ? "WORK" : "do NOT work - send these numbers to Claude");
  return ok;
}

void squares() {
  Serial.println("5. squares (4 s): WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  Serial.println("   wrong corners? change ORIENT at the top (0 -> 1 -> 2 -> 3) and upload again");
  const int s = 64, m = 16;
  block(0, 0, kW, kH, 0, 0, 0);
  block(m, m, s, s, 252, 252, 252);
  block(kW - m - s, m, s, s, 252, 252, 0);
  block(m, kH - m - s, s, s, 0, 252, 252);
  block(kW - m - s, kH - m - s, s, s, 252, 0, 252);
  block((kW - s) / 2, (kH - s) / 2, s, s, 252, 160, 0);
  delay(4000);
}

void face() {
  uint32_t t0 = millis();
  static uint8_t raw[kW * 3];
  static lgfx::rgb888_t strip[kW * STRIP_ROWS];
  for (int y0 = 0; y0 < kH; y0 += STRIP_ROWS) {
    for (int r = 0; r < STRIP_ROWS; r++) {
      renderFaceRow(y0 + r, raw, false, false);
      for (int i = 0; i < kW; i++) strip[r * kW + i] = lgfx::rgb888_t(raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]);
    }
    setArea(0, y0, kW, STRIP_ROWS);
    tft.startWrite();
    tft.writeCommand(0x2C);
    tft.writePixels(strip, kW * STRIP_ROWS);
    tft.endWrite();
  }
  Serial.printf("6. face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("==================== Screen fix test 1.0 (ILI9488, %d MHz, orientation %02X) ====================\n",
                SPI_MHZ, kMadctl[ORIENT]);
  bool ok = tft.init();
  tft.setRotation(1);
  uint32_t id = rd(0x04);
  Serial.printf("1. init %s; ID %08lX -> %s\n", ok ? "ok" : "FAILED", (unsigned long)id,
                hasCode(id, 0x548066, 24) ? "ILI9488 confirmed" : (id ? "unexpected ID" : "no reply (check SDO -> GPIO13)"));
  wakeIfNeeded();
  cmd1(0x3A, 0x66);             // 18-bit colour
  cmd1(0x36, kMadctl[ORIENT]);  // landscape orientation
  uint8_t mad = (uint8_t)(rd(0x0B) >> 24), pf = (uint8_t)(rd(0x0C) >> 24);
  Serial.printf("3. orientation reads %02X (wrote %02X), colour format reads %02X\n", mad, kMadctl[ORIENT], pf);
  areaCheck();
  squares();
  face();
  Serial.println("7. power mode every 2 s for 20 s (should stay 9C):");
}

void loop() {
  static int n = 0;
  if (n < 10) {
    delay(2000);
    Serial.printf("   %2d s: power mode %02X\n", (n + 1) * 2, powerMode());
    n++;
    if (n == 10) Serial.println("Done. Copy everything to Claude, with a photo of the screen.");
  } else {
    delay(1000);
  }
}
