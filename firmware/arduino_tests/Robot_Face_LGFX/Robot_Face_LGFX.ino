// Robot face 3.0 (LovyanGFX + ILI9488) - one static, anti-aliased face on the 3.5" 480 x 320 SPI screen.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (Library Manager: "LovyanGFX").
//
// What the driver + speed test showed (photo of test 1, ILI9488 driver at 1 MHz):
//   * with the ILI9488 driver, small shapes land as real shapes in the right places
//     (with the ILI9481 driver they turned into stripes);
//   * in landscape rotation 1 the picture is turned 180 degrees on this screen -> rotation 3;
//   * very long single transfers (a whole-screen fill) went wrong, short ones worked.
// So this version uses the ILI9488 driver, rotation 3, no DMA, and sends everything in strips of
// 10 rows (14 KB each). The face is the anti-aliased one computed row by row.
//
// Stages (screen + Serial Monitor at 115200):
//   1. black, then 5 squares (3 s): WHITE top-left, YELLOW top-right, CYAN bottom-left,
//      MAGENTA bottom-right, ORANGE centre - tells whether the orientation is right
//   2. the face, drawn top to bottom in strips
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ---------------- settings ----------------
#define SPI_MHZ 1    // 1 MHz is what worked. Try 4 later: if the face is still clean, keep 4
#define ROTATION 3   // 3 = turned 180 degrees from rotation 1 (the test showed 1 is upside down)
#define MIRROR 0     // 1 = face mirrored left/right
#define SWAP_RB 0    // 1 = red and blue swapped (pink cheeks look blue)
#define STRIP_ROWS 10

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- screen: LovyanGFX + ILI9488 on SPI2, mode 0, no DMA ----------------
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9488 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = SPI_MHZ * 1000000;
      cfg.freq_read = SPI_MHZ * 1000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = 0;  // no DMA: every byte goes out through the CPU, in short pieces
      cfg.pin_sclk = 12;    // SCK
      cfg.pin_mosi = 11;    // SDI / MOSI
      cfg.pin_miso = -1;    // SDO not connected
      cfg.pin_dc = 2;       // DC / RS
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 47;
      cfg.pin_rst = 1;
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

// ---------------- drawing in strips ----------------

static lgfx::rgb888_t g_strip[kW * STRIP_ROWS];

static inline lgfx::rgb888_t px(uint8_t r, uint8_t g, uint8_t b) {
  return SWAP_RB ? lgfx::rgb888_t(b, g, r) : lgfx::rgb888_t(r, g, b);
}

// Solid rectangle sent in strips of STRIP_ROWS rows.
void stripRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < w * STRIP_ROWS; i++) g_strip[i] = px(r, g, b);
  for (int yy = y; yy < y + h; yy += STRIP_ROWS) {
    int rows = (y + h - yy) < STRIP_ROWS ? (y + h - yy) : STRIP_ROWS;
    tft.pushImage(x, yy, w, rows, g_strip);
  }
}

void squareCheck() {
  Serial.println("STAGE 1 (3 s): black with 5 squares:");
  Serial.println("  WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  Serial.println("  If they are in the opposite corners, change ROTATION from 3 to 1.");
  const int s = 64, m = 16;
  stripRect(0, 0, kW, kH, 0, 0, 0);
  stripRect(m, m, s, s, 255, 255, 255);
  stripRect(kW - m - s, m, s, s, 255, 255, 0);
  stripRect(m, kH - m - s, s, s, 0, 255, 255);
  stripRect(kW - m - s, kH - m - s, s, s, 255, 0, 255);
  stripRect((kW - s) / 2, (kH - s) / 2, s, s, 255, 160, 0);
  delay(3000);
}

void drawFace() {
  uint32_t t0 = millis();
  static uint8_t raw[kW * 3];
  for (int y0 = 0; y0 < kH; y0 += STRIP_ROWS) {
    for (int r = 0; r < STRIP_ROWS; r++) {
      renderFaceRow(y0 + r, raw, false, MIRROR);
      for (int i = 0; i < kW; i++) g_strip[r * kW + i] = px(raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]);
    }
    tft.pushImage(0, y0, kW, STRIP_ROWS, g_strip);
  }
  Serial.printf("STAGE 2: face drawn in %lu ms.\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face 3.0 - LovyanGFX, ILI9488, SPI2, %d MHz, no DMA, rotation %d\n", SPI_MHZ, ROTATION);
  bool ok = tft.init();
  tft.setRotation(ROTATION);
  Serial.printf("init: %s, size %d x %d\n", ok ? "ok" : "FAILED", (int)tft.width(), (int)tft.height());
  squareCheck();
  drawFace();
  Serial.println("Done. The face stays on the screen.");
}

void loop() { delay(1000); }
