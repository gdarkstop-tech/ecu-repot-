// NOTE (2026-12-07): on the real screen this no-library version showed only white, while
// LovyanGFX + ILI9481 shows colours. Use ../Robot_Face_LGFX/Robot_Face_LGFX.ino instead.
//
// Robot face 1.0 - one static, anti-aliased face on the 3.5" 480 x 320 SPI screen.
// ESP32-S3 N16R8, Arduino IDE. No extra libraries are needed (uses the built-in SPI library).
//
// Built to work the same way as the full-screen colour test that already works:
//  * The face is computed one row at a time and sent inside ONE full-screen window, exactly
//    like a full-screen colour fill. No sprite, no PSRAM, no DMA, no small windows.
//  * Pixels are sent as 3 bytes (18-bit colour), as LovyanGFX does for this panel on SPI.
//  * The start-up commands are LovyanGFX's ILI9481 ones (the driver that showed colours),
//    with the same pins, SPI2 bus, 4 MHz and SPI mode 0.
//  * Before the face, a 5-second CHECK screen draws 5 small squares, each in its own small
//    window. The Serial Monitor says what you should see: it tells us whether small windows
//    work on this screen (that is what LovyanGFX uses for circles, rectangles and text).
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <SPI.h>
#include <math.h>

// ---------------- settings ----------------
#define PIN_CS 47
#define PIN_RST 1
#define PIN_DC 2
#define PIN_MOSI 11
#define PIN_SCK 12
#define SPI_HZ 4000000  // the speed that works

#define PANEL_ILI9481 1      // 1 = ILI9481 start-up (worked). 0 = ILI9488 start-up (to compare)
#define COLOR_BGR 1          // 1 = BGR colour order (LovyanGFX default). 0 if red and blue swap
#define TURN_180 0           // 1 = the face is upside down: turn it (done in software)
#define MIRROR 0             // 1 = mirror left/right (done in software)
#define SHOW_WINDOW_CHECK 1  // 1 = show the 5-square check for 5 s before the face

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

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

// ---------------- panel ----------------

struct InitStep {
  uint8_t cmd, len;
  uint8_t data[15];
  uint16_t waitMs;
};

#if PANEL_ILI9481
// LovyanGFX Panel_ILI9481 start-up list.
const InitStep kInit[] = {
    {0x11, 0, {0}, 120},                                // sleep out
    {0xD0, 3, {0x07, 0x42, 0x18}, 0},                   // power setting
    {0xD1, 3, {0x00, 0x07, 0x10}, 0},                   // VCOM
    {0xD2, 2, {0x01, 0x02}, 0},                         // power setting, normal mode
    {0xC0, 5, {0x10, 0x3B, 0x00, 0x02, 0x11}, 0},       // panel driving
    {0xC5, 1, {0x03}, 0},                               // frame rate
    {0xC8, 12, {0x00, 0x44, 0x06, 0x44, 0x0A, 0x08, 0x17, 0x33, 0x77, 0x44, 0x08, 0x0C}, 0},  // gamma
    {0x11, 0, {0}, 120},                                // sleep out
    {0x38, 0, {0}, 0},                                  // idle mode off
    {0x29, 0, {0}, 100},                                // display on
};
#else
// ILI9488 start-up list (panel makers' reference values).
const InitStep kInit[] = {
    {0x01, 0, {0}, 150},  // software reset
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
    {0x11, 0, {0}, 120},  // sleep out
    {0x29, 0, {0}, 25},   // display on
};
#endif

static uint8_t g_row[kW * 3];

void command(uint8_t c, const uint8_t* data, int n) {
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  SPI.transfer(c);
  digitalWrite(PIN_DC, HIGH);
  if (n > 0) SPI.writeBytes(data, n);
  digitalWrite(PIN_CS, HIGH);
}

void command1(uint8_t c, uint8_t v) { command(c, &v, 1); }

// Sets the drawing window and starts pixel data (CS stays LOW until endPixels()).
void beginPixels(int x, int y, int w, int h) {
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t xs[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ys[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  command(0x2A, xs, 4);  // column range
  command(0x2B, ys, 4);  // row range
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  SPI.transfer(0x2C);    // memory write: pixels follow
  digitalWrite(PIN_DC, HIGH);
}

void endPixels() { digitalWrite(PIN_CS, HIGH); }

void panelStart() {
  digitalWrite(PIN_RST, HIGH);
  delay(10);
  digitalWrite(PIN_RST, LOW);
  delay(20);
  digitalWrite(PIN_RST, HIGH);
  delay(150);
  for (const InitStep& s : kInit) {
    command(s.cmd, s.data, s.len);
    if (s.waitMs) delay(s.waitMs);
  }
  command1(0x3A, 0x66);                       // 18-bit colour: 3 bytes per pixel
  command1(0x36, COLOR_BGR ? 0x28 : 0x20);    // landscape (row/column exchange) + colour order
  command(0x20, nullptr, 0);                  // colour inversion off
}

// Small filled rectangle in its own window (used only by the check screen).
void fillRectSmall(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  if (TURN_180) x = kW - x - w, y = kH - y - h;
  if (MIRROR) x = kW - x - w;
  for (int i = 0; i < w; i++) g_row[i * 3] = r, g_row[i * 3 + 1] = g, g_row[i * 3 + 2] = b;
  beginPixels(x, y, w, h);
  for (int j = 0; j < h; j++) SPI.writeBytes(g_row, w * 3);
  endPixels();
}

void windowCheck() {
  Serial.println("CHECK (5 s): on black you should see 5 squares:");
  Serial.println("  RED top-left, GREEN top-right, BLUE bottom-left, WHITE bottom-right, YELLOW centre.");
  Serial.println("  If you see thin lines or one stripe instead of squares, small windows do not work -");
  Serial.println("  tell Claude exactly what you see.");
  fillRectSmall(0, 0, kW, kH, 0, 0, 0);
  const int s = 64, m = 16;
  fillRectSmall(m, m, s, s, 255, 0, 0);
  fillRectSmall(kW - m - s, m, s, s, 0, 255, 0);
  fillRectSmall(m, kH - m - s, s, s, 0, 0, 255);
  fillRectSmall(kW - m - s, kH - m - s, s, s, 255, 255, 255);
  fillRectSmall((kW - s) / 2, (kH - s) / 2, s, s, 255, 255, 0);
  delay(5000);
}

void drawFace() {
  uint32_t t0 = millis();
  beginPixels(0, 0, kW, kH);  // one full-screen window, like the colour test
  for (int row = 0; row < kH; row++) {
    renderFaceRow(row, g_row, TURN_180, MIRROR);
    SPI.writeBytes(g_row, sizeof(g_row));
  }
  endPixels();
  Serial.printf("Face drawn in %lu ms.\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  pinMode(PIN_CS, OUTPUT);
  pinMode(PIN_DC, OUTPUT);
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  digitalWrite(PIN_DC, HIGH);
  digitalWrite(PIN_RST, HIGH);

  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face 1.0 - %s start-up, %d MHz, SPI mode 0\n", PANEL_ILI9481 ? "ILI9481" : "ILI9488",
                SPI_HZ / 1000000);

  SPI.begin(PIN_SCK, 13, PIN_MOSI, -1);  // SPI2 (FSPI). GPIO13 = MISO, unused. CS driven by this sketch
  SPI.beginTransaction(SPISettings(SPI_HZ, MSBFIRST, SPI_MODE0));
  panelStart();
  if (SHOW_WINDOW_CHECK) windowCheck();
  drawFace();
  Serial.println("Done. The face stays on the screen.");
}

void loop() { delay(1000); }
