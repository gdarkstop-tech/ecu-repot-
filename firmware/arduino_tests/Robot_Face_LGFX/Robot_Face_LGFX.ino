// Robot face 4.0 (LovyanGFX + ILI9488) - a full 480 x 320 face on the 3.5" SPI screen.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (Library Manager: "LovyanGFX").
//
// Evidence so far:
//   * wiring: CS, RESET, DC, SDI and SCK all reach the screen at about 3.2 V (multimeter test);
//   * ILI9481 driver: full-screen colours work, but small shapes turn into stripes;
//   * ILI9488 driver at 1 MHz (driver + speed test, test 1): small shapes land as real shapes in
//     the right places, but the whole picture is turned 180 degrees in rotation 1;
//   * changing that setup (rotation 3, DMA off) gave a white screen.
// So this sketch copies the test-1 setup exactly (ILI9488, SPI2, 1 MHz, mode 0, DMA on,
// rotation 1) and turns the picture 180 degrees in software. Large areas are sent in strips of
// 10 rows (never one huge fill).
//
// Stages (screen + Serial Monitor at 115200):
//   1. black + 5 squares (4 s): WHITE top-left, YELLOW top-right, CYAN bottom-left,
//      MAGENTA bottom-right, ORANGE centre
//   2. a simple face from basic shapes (5 s)
//   3. the smooth face (anti-aliased, computed pixel by pixel) - it stays on the screen
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ---------------- settings ----------------
#define SPI_MHZ 1      // the speed that drew correct shapes
#define FLIP_180 1     // 1 = turn the picture 180 degrees in software (needed in the test)
#define MIRROR 0       // 1 = mirror left/right
#define SWAP_RB 0      // 1 = red and blue swapped (pink cheeks look blue)
#define SMOOTH_FACE 1  // 1 = finish with the smooth face; 0 = keep the simple face from stage 2
#define STRIP_ROWS 10

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- screen: same settings as the test that drew correct shapes ----------------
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
      b.freq_read = SPI_MHZ * 1000000;
      b.spi_3wire = false;
      b.use_lock = true;
      b.dma_channel = SPI_DMA_CH_AUTO;
      b.pin_sclk = 12;  // SCK
      b.pin_mosi = 11;  // SDI / MOSI
      b.pin_miso = -1;  // SDO not connected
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
      c.readable = false;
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

// ---------------- drawing helpers: 180-degree turn (and mirror) done in software ----------------

const bool kFlipX = (FLIP_180 != 0) != (MIRROR != 0);
const bool kFlipY = FLIP_180 != 0;

uint32_t col(uint8_t r, uint8_t g, uint8_t b) {
  return SWAP_RB ? tft.color888(b, g, r) : tft.color888(r, g, b);
}

int tx(int x) { return kFlipX ? kW - 1 - x : x; }
int ty(int y) { return kFlipY ? kH - 1 - y : y; }

// Filled rectangle, sent in strips of STRIP_ROWS rows.
void rectF(int x, int y, int w, int h, uint32_t c) {
  if (kFlipX) x = kW - x - w;
  if (kFlipY) y = kH - y - h;
  for (int yy = y; yy < y + h; yy += STRIP_ROWS) {
    int rows = (y + h - yy) < STRIP_ROWS ? (y + h - yy) : STRIP_ROWS;
    tft.fillRect(x, yy, w, rows, c);
  }
}

void roundRectF(int x, int y, int w, int h, int r, uint32_t c) {
  if (kFlipX) x = kW - x - w;
  if (kFlipY) y = kH - y - h;
  tft.fillRoundRect(x, y, w, h, r, c);
}

void circleF(int x, int y, int r, uint32_t c) { tft.fillCircle(tx(x), ty(y), r, c); }
void ellipseF(int x, int y, int rx, int ry, uint32_t c) { tft.fillEllipse(tx(x), ty(y), rx, ry, c); }

// Arc: angles in degrees, 0 = right, growing clockwise (screen y points down).
void arcF(int x, int y, int r0, int r1, float a0, float a1, uint32_t c) {
  float b0 = a0, b1 = a1;
  if (kFlipX) b0 = 180 - a1, b1 = 180 - a0;
  if (kFlipY) {
    float t0 = -b1, t1 = -b0;
    b0 = t0, b1 = t1;
  }
  while (b0 < 0) b0 += 360, b1 += 360;
  tft.fillArc(tx(x), ty(y), r0, r1, b0, b1, c);
}

// ---------------- stages ----------------

void stage1Squares() {
  Serial.println("STAGE 1 (4 s): black with 5 squares:");
  Serial.println("  WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  Serial.println("  Upside down (white bottom-right)? set FLIP_180 to 0.");
  const int s = 64, m = 16;
  rectF(0, 0, kW, kH, col(0, 0, 0));
  rectF(m, m, s, s, col(255, 255, 255));
  rectF(kW - m - s, m, s, s, col(255, 255, 0));
  rectF(m, kH - m - s, s, s, col(0, 255, 255));
  rectF(kW - m - s, kH - m - s, s, s, col(255, 0, 255));
  rectF((kW - s) / 2, (kH - s) / 2, s, s, col(255, 160, 0));
  delay(4000);
}

void stage2SimpleFace() {
  Serial.println("STAGE 2 (5 s): simple face from basic shapes");
  const int cx = kW / 2;
  rectF(0, 0, kW, kH, col(120, 220, 180));  // mint background, in strips
  const uint32_t ink = col(22, 32, 40), shine = col(255, 255, 255), cheek = col(255, 140, 160);
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 92;
    roundRectF(ex - 32, 80, 64, 96, 32, ink);  // eye
    circleF(ex + 11, 104, 12, shine);          // big shine
    circleF(ex - 12, 150, 6, shine);           // small shine
    ellipseF(cx + side * 150, 204, 34, 18, cheek);
  }
  arcF(cx, 176, 59, 73, 35, 145, ink);  // smile
  delay(5000);
}

void stage3SmoothFace() {
  Serial.println("STAGE 3: smooth face, sent in strips (about 4 s at 1 MHz)");
  uint32_t t0 = millis();
  static uint8_t raw[kW * 3];
  static lgfx::rgb888_t strip[kW * STRIP_ROWS];
  for (int y0 = 0; y0 < kH; y0 += STRIP_ROWS) {
    for (int r = 0; r < STRIP_ROWS; r++) {
      renderFaceRow(y0 + r, raw, FLIP_180, MIRROR);
      for (int i = 0; i < kW; i++) {
        uint8_t R = raw[i * 3], G = raw[i * 3 + 1], B = raw[i * 3 + 2];
        strip[r * kW + i] = SWAP_RB ? lgfx::rgb888_t(B, G, R) : lgfx::rgb888_t(R, G, B);
      }
    }
    tft.pushImage(0, y0, kW, STRIP_ROWS, strip);
  }
  Serial.printf("  smooth face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face 4.0 - LovyanGFX ILI9488, SPI2, %d MHz, DMA on, rotation 1, turned in software\n",
                SPI_MHZ);
  bool ok = tft.init();
  tft.setRotation(1);
  Serial.printf("init: %s, size %d x %d (must be 480 x 320)\n", ok ? "ok" : "FAILED", (int)tft.width(),
                (int)tft.height());
  stage1Squares();
  stage2SimpleFace();
  if (SMOOTH_FACE) stage3SmoothFace();
  Serial.println("Done. The face stays on the screen.");
}

void loop() { delay(1000); }
