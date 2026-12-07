// Screen link check 1.0 - finds out what the 3.5" SPI screen really is, whether commands reach
// it intact, and draws the face over a slow, software-driven link.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (only for stage 1).
//
// Why: full-screen colours work, but small drawing areas and pictures come out scrambled, and
// differently from run to run. That points at commands being garbled on the way to the screen
// (wiring / ground / signal quality), not at the drawing code. This sketch measures it.
//
// Stages (screen + Serial Monitor at 115200):
//   1. LovyanGFX: full-screen RED, GREEN, BLUE        (the part that already works)
//   2. SLOW LINK: reads the chip ID and checks that a setting written to the screen reads back
//      the same, 5 times. Needs the screen's SDO pin wired to GPIO13 (one extra wire).
//   3. SLOW LINK: 5 small squares                      (do small drawing areas work?)
//   4. SLOW LINK: the face                             (one full screen, about 5 seconds)
// The slow link switches the pins in software at about 0.8 MHz with gentler signal edges.
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <driver/gpio.h>
#include <math.h>

// ---------------- settings ----------------
#define PIN_CS 47
#define PIN_RST 1
#define PIN_DC 2
#define PIN_MOSI 11  // screen SDI
#define PIN_SCK 12   // screen SCK
#define PIN_MISO 13  // screen SDO - please connect it for stage 2

#define PANEL 0     // 0 = pick from the chip ID (ILI9481 if unknown), 1 = ILI9481, 2 = ILI9488, 3 = ST7796
#define TURN_180 0  // 1 = face upside down
#define MIRROR 0    // 1 = face mirrored
#define SWAP_RB 0   // 1 = red and blue swapped (pink cheeks look blue)

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- start-up lists ----------------

struct InitStep {
  uint8_t cmd, len;
  uint8_t data[15];
  uint16_t waitMs;
};

const InitStep kIli9481[] = {  // LovyanGFX Panel_ILI9481
    {0x11, 0, {0}, 120},
    {0xD0, 3, {0x07, 0x42, 0x18}, 0},
    {0xD1, 3, {0x00, 0x07, 0x10}, 0},
    {0xD2, 2, {0x01, 0x02}, 0},
    {0xC0, 5, {0x10, 0x3B, 0x00, 0x02, 0x11}, 0},
    {0xC5, 1, {0x03}, 0},
    {0xC8, 12, {0x00, 0x44, 0x06, 0x44, 0x0A, 0x08, 0x17, 0x33, 0x77, 0x44, 0x08, 0x0C}, 0},
    {0x11, 0, {0}, 120},
    {0x38, 0, {0}, 0},
    {0x29, 0, {0}, 100},
};

const InitStep kIli9488[] = {  // panel makers' reference values
    {0x01, 0, {0}, 150},
    {0xE0, 15, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F}, 0},
    {0xE1, 15, {0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F}, 0},
    {0xC0, 2, {0x17, 0x15}, 0},
    {0xC1, 1, {0x41}, 0},
    {0xC5, 3, {0x00, 0x12, 0x80}, 0},
    {0xB0, 1, {0x00}, 0},
    {0xB1, 1, {0xA0}, 0},
    {0xB4, 1, {0x02}, 0},
    {0xB6, 3, {0x02, 0x02, 0x3B}, 0},
    {0xB7, 1, {0xC6}, 0},
    {0xF7, 4, {0xA9, 0x51, 0x2C, 0x82}, 0},
    {0x11, 0, {0}, 120},
    {0x29, 0, {0}, 25},
};

const InitStep kSt7796[] = {  // minimal set accepted by ST7796
    {0x01, 0, {0}, 150},
    {0x11, 0, {0}, 120},
    {0x29, 0, {0}, 25},
};

// ---------------- stage 1: LovyanGFX + ILI9481 (known to show full-screen colours) ----------------
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9481 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 4000000;
      cfg.freq_read = 4000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_SCK;
      cfg.pin_mosi = PIN_MOSI;
      cfg.pin_miso = -1;
      cfg.pin_dc = PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = PIN_CS;
      cfg.pin_rst = PIN_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 320;
      cfg.panel_height = 480;
      cfg.memory_width = 320;
      cfg.memory_height = 480;
      cfg.readable = false;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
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

// ---------------- slow link (software-driven pins) ----------------

static inline void pinSet(int pin, int v) { gpio_set_level((gpio_num_t)pin, v); }

void slowBegin() {
  const int outs[] = {PIN_CS, PIN_DC, PIN_RST, PIN_MOSI, PIN_SCK};
  for (int p : outs) {
    pinMode(p, OUTPUT);
    gpio_set_drive_capability((gpio_num_t)p, GPIO_DRIVE_CAP_1);  // gentler edges on long wires
  }
  pinMode(PIN_MISO, INPUT_PULLDOWN);  // nothing connected reads 0
  pinSet(PIN_CS, 1), pinSet(PIN_SCK, 0), pinSet(PIN_DC, 1), pinSet(PIN_RST, 1);
}

void slowByte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    pinSet(PIN_MOSI, (b >> i) & 1);
    delayMicroseconds(1);  // data settles before the clock edge
    pinSet(PIN_SCK, 1);
    pinSet(PIN_SCK, 0);
  }
}

uint64_t slowBitsIn(int n) {
  uint64_t v = 0;
  for (int i = 0; i < n; i++) {
    pinSet(PIN_SCK, 1);
    delayMicroseconds(2);
    v = (v << 1) | (uint64_t)gpio_get_level((gpio_num_t)PIN_MISO);
    pinSet(PIN_SCK, 0);
    delayMicroseconds(2);
  }
  return v;
}

void slowCmd(uint8_t c, const uint8_t* d, int n) {
  pinSet(PIN_CS, 0);
  pinSet(PIN_DC, 0);
  slowByte(c);
  pinSet(PIN_DC, 1);
  for (int i = 0; i < n; i++) slowByte(d[i]);
  pinSet(PIN_CS, 1);
}

void slowCmd1(uint8_t c, uint8_t v) { slowCmd(c, &v, 1); }

// Sends command c and reads `bits` bits back (the screen's SDO must be on GPIO13).
uint64_t slowRead(uint8_t c, int bits) {
  pinSet(PIN_CS, 0);
  pinSet(PIN_DC, 0);
  slowByte(c);
  pinSet(PIN_DC, 1);
  uint64_t v = slowBitsIn(bits);
  pinSet(PIN_CS, 1);
  return v;
}

// True if `code` (bits wide) appears anywhere in the read-back value: chips differ in how many
// dummy bits come before the answer, so every position is checked.
bool hasCode(uint64_t v, int bits, uint32_t code, int codeBits) {
  uint64_t mask = (codeBits >= 64) ? ~0ull : ((1ull << codeBits) - 1);
  for (int s = 0; s + codeBits <= bits; s++)
    if (((v >> s) & mask) == code) return true;
  return false;
}

void slowReset() {
  pinSet(PIN_RST, 1);
  delay(10);
  pinSet(PIN_RST, 0);
  delay(20);
  pinSet(PIN_RST, 1);
  delay(150);
}

void runList(const InitStep* s, int n) {
  for (int i = 0; i < n; i++) {
    slowCmd(s[i].cmd, s[i].data, s[i].len);
    if (s[i].waitMs) delay(s[i].waitMs);
  }
}

// ---------------- stages ----------------

int g_panel = 1;  // 1 = ILI9481, 2 = ILI9488, 3 = ST7796

void stage1Colours() {
  Serial.println("STAGE 1: LovyanGFX full-screen RED, GREEN, BLUE (1 s each)");
  tft.init();
  tft.setRotation(1);
  const uint32_t cols[] = {TFT_RED, TFT_GREEN, TFT_BLUE};
  for (uint32_t c : cols) {
    tft.fillScreen(c);
    delay(1000);
  }
  tft.releaseBus();  // hand the pins back for the slow link
}

void stage2Identify() {
  Serial.println("STAGE 2: slow link - chip ID and read-back check (SDO must be on GPIO13)");
  slowBegin();
  slowReset();
  slowCmd(0x11, nullptr, 0);  // sleep out (some chips only answer when awake)
  delay(120);
  uint64_t rddid = slowRead(0x04, 40);
  uint64_t id4 = slowRead(0xD3, 40);
  uint64_t bf = slowRead(0xBF, 56);
  Serial.printf("  raw ID replies: 04h=%010llX  D3h=%010llX  BFh=%014llX\n", rddid, id4, bf);
  const char* chip = "unknown";
  int guess = 1;
  if (hasCode(bf, 56, 0x9481, 16)) chip = "ILI9481", guess = 1;
  else if (hasCode(id4, 40, 0x9488, 16)) chip = "ILI9488", guess = 2;
  else if (hasCode(id4, 40, 0x9486, 16)) chip = "ILI9486", guess = 2;
  else if (hasCode(id4, 40, 0x7796, 16)) chip = "ST7796", guess = 3;
  bool silent = rddid == 0 && id4 == 0 && bf == 0;
  if (silent) Serial.println("  No reply at all: the screen's SDO pin is not on GPIO13 (or not connected).");
  else Serial.printf("  Chip ID: %s\n", chip);
  g_panel = PANEL ? PANEL : guess;

  // Write two different orientation values and read each back 5 times.
  int good = 0, total = 0;
  const uint8_t tries[] = {0x28, 0x48};
  for (uint8_t want : tries) {
    slowCmd1(0x36, want);
    for (int i = 0; i < 5; i++) {
      uint64_t v = slowRead(0x0B, 24);
      bool ok = hasCode(v, 24, want, 8);
      good += ok, total++;
      if (i == 0) Serial.printf("  wrote 0x%02X, read back raw %06llX -> %s\n", want, v, ok ? "match" : "NO match");
    }
  }
  if (silent) Serial.println("  Read-back check skipped (no reply).");
  else if (good == total) Serial.printf("  LINK OK: %d/%d read-backs matched. Commands reach the screen intact.\n", good, total);
  else Serial.printf("  LINK PROBLEM: only %d/%d read-backs matched. Check the GND wire and shorten the wires.\n", good, total);
}

void startPanel() {
  slowReset();
  const char* name = g_panel == 2 ? "ILI9488" : g_panel == 3 ? "ST7796" : "ILI9481";
  if (g_panel == 2) runList(kIli9488, sizeof(kIli9488) / sizeof(kIli9488[0]));
  else if (g_panel == 3) runList(kSt7796, sizeof(kSt7796) / sizeof(kSt7796[0]));
  else runList(kIli9481, sizeof(kIli9481) / sizeof(kIli9481[0]));
  slowCmd1(0x3A, 0x66);  // 18-bit colour, 3 bytes per pixel
  slowCmd1(0x36, 0x28);  // landscape (row/column exchange) + BGR
  slowCmd(0x20, nullptr, 0);
  Serial.printf("  start-up list used: %s\n", name);
}

void slowArea(int x, int y, int w, int h) {
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t xs[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ys[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  slowCmd(0x2A, xs, 4);
  slowCmd(0x2B, ys, 4);
  pinSet(PIN_CS, 0);
  pinSet(PIN_DC, 0);
  slowByte(0x2C);
  pinSet(PIN_DC, 1);  // pixels follow; CS stays low until the caller ends
}

void slowRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  if (TURN_180) x = kW - x - w, y = kH - y - h;
  if (MIRROR) x = kW - x - w;
  slowArea(x, y, w, h);
  for (long i = 0; i < (long)w * h; i++) slowByte(r), slowByte(g), slowByte(b);
  pinSet(PIN_CS, 1);
}

void stage3Squares() {
  Serial.println("STAGE 3: slow link - black, then 5 squares (about 6 s to draw):");
  Serial.println("  RED top-left, GREEN top-right, BLUE bottom-left, WHITE bottom-right, YELLOW centre.");
  startPanel();
  slowRect(0, 0, kW, kH, 0, 0, 0);
  const int s = 64, m = 16;
  slowRect(m, m, s, s, 255, 0, 0);
  slowRect(kW - m - s, m, s, s, 0, 255, 0);
  slowRect(m, kH - m - s, s, s, 0, 0, 255);
  slowRect(kW - m - s, kH - m - s, s, s, 255, 255, 255);
  slowRect((kW - s) / 2, (kH - s) / 2, s, s, 255, 255, 0);
  Serial.println("  Squares done (shown for 5 s). Photo please!");
  delay(5000);
}

void stage4Face() {
  Serial.println("STAGE 4: slow link - the face (about 5 s to draw)");
  uint32_t t0 = millis();
  static uint8_t row[kW * 3];
  slowArea(0, 0, kW, kH);
  for (int y = 0; y < kH; y++) {
    renderFaceRow(y, row, TURN_180, MIRROR);
    for (int i = 0; i < kW; i++) {
      uint8_t r = row[i * 3], g = row[i * 3 + 1], b = row[i * 3 + 2];
      if (SWAP_RB) slowByte(b), slowByte(g), slowByte(r);
      else slowByte(r), slowByte(g), slowByte(b);
    }
  }
  pinSet(PIN_CS, 1);
  Serial.printf("  Face drawn in %lu ms. Photo please!\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("==================== Screen link check 1.0 ====================");
  stage1Colours();
  stage2Identify();
  stage3Squares();
  stage4Face();
  Serial.println("Done. Copy everything above to Claude, with photos of stage 3 and stage 4.");
}

void loop() { delay(1000); }
