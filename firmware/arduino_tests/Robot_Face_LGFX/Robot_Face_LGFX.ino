// Robot face 2.0 (LovyanGFX) - one static, anti-aliased face on the 3.5" 480 x 320 SPI screen.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (Library Manager: "LovyanGFX").
//
// It uses LovyanGFX with the ILI9481 driver: the combination that already showed full-screen
// colours on this screen. Three stages, each reported on the Serial Monitor (115200):
//   1. full-screen RED, GREEN, BLUE  - the same fills as the colour test that worked
//   2. CHECK: 5 small squares        - shows whether small shapes land in the right place
//   3. the face                      - one full-screen write, computed row by row
// No sprite, no PSRAM. Colours use LovyanGFX's typed colours, so there is no RGB565/RGB888 mix-up.
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ---------------- settings ----------------
#define ROTATION 1           // 1 = landscape (as used before). The screen must report 480 x 320
#define TURN_180 0           // 1 = the face is upside down: turn it (done in software)
#define MIRROR 0             // 1 = mirror left/right (done in software)
#define SHOW_WINDOW_CHECK 1  // 1 = show the 5-square check for 5 s before the face

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- screen: LovyanGFX + ILI9481 on SPI2, 4 MHz, mode 0 ----------------
// If your working colour-test sketch has a different LGFX class, paste it over this one.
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
      cfg.pin_sclk = 12;  // SCK
      cfg.pin_mosi = 11;  // SDI / MOSI
      cfg.pin_miso = -1;  // SDO not connected
      cfg.pin_dc = 2;     // DC / RS
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 47;
      cfg.pin_rst = 1;
      cfg.pin_busy = -1;
      cfg.panel_width = 320;   // the panel's own (portrait) size; ROTATION 1 makes it 480 x 320
      cfg.panel_height = 480;
      cfg.memory_width = 320;
      cfg.memory_height = 480;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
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

// ---------------- stages ----------------

static lgfx::rgb888_t g_row[kW];

void colourStage() {
  Serial.println("STAGE 1: full-screen colours (0.8 s each):");
  const struct { const char* name; uint32_t c; } kColours[] = {
      {"RED", TFT_RED}, {"GREEN", TFT_GREEN}, {"BLUE", TFT_BLUE}};
  for (auto& k : kColours) {
    tft.fillScreen(k.c);
    Serial.printf("  %s <- the screen should be %s now\n", k.name, k.name);
    delay(800);
  }
}

void squareCheck() {
  Serial.println("STAGE 2 (5 s): on black you should see 5 squares:");
  Serial.println("  RED top-left, GREEN top-right, BLUE bottom-left, WHITE bottom-right, YELLOW centre.");
  Serial.println("  Thin lines or one stripe instead of squares means small shapes go wrong - tell Claude.");
  const int w = tft.width(), h = tft.height(), s = 64, m = 16;
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(m, m, s, s, TFT_RED);
  tft.fillRect(w - m - s, m, s, s, TFT_GREEN);
  tft.fillRect(m, h - m - s, s, s, TFT_BLUE);
  tft.fillRect(w - m - s, h - m - s, s, s, TFT_WHITE);
  tft.fillRect((w - s) / 2, (h - s) / 2, s, s, TFT_YELLOW);
  delay(5000);
}

void drawFace() {
  uint32_t t0 = millis();
  static uint8_t raw[kW * 3];
  tft.startWrite();
  tft.setAddrWindow(0, 0, kW, kH);  // one full-screen window
  for (int row = 0; row < kH; row++) {
    renderFaceRow(row, raw, TURN_180, MIRROR);
    for (int i = 0; i < kW; i++) g_row[i] = lgfx::rgb888_t(raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]);
    tft.writePixels(g_row, kW);
  }
  tft.endWrite();
  Serial.printf("STAGE 3: face drawn in %lu ms.\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("Robot face 2.0 - LovyanGFX, ILI9481, SPI2, 4 MHz, mode 0");

  bool ok = tft.init();
  tft.setRotation(ROTATION);
  Serial.printf("init: %s, size %d x %d (must be 480 x 320)\n", ok ? "ok" : "FAILED", (int)tft.width(),
                (int)tft.height());
  if (tft.width() != kW || tft.height() != kH)
    Serial.println("!!! Size is not 480 x 320: change ROTATION (try 3) and upload again.");

  colourStage();
  if (SHOW_WINDOW_CHECK) squareCheck();
  drawFace();
  Serial.println("Done. The face stays on the screen.");
}

void loop() { delay(1000); }
