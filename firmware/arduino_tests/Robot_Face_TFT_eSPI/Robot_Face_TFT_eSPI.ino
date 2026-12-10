// Robot face - TFT_eSPI version 1.0: the same tests and face, with a different library.
// ESP32-S3 N16R8, Arduino IDE, TFT_eSPI 2.5.43 (Library Manager: "TFT_eSPI" by Bodmer).
//
// BEFORE UPLOADING: TFT_eSPI takes its settings from the library folder. Copy the contents of
// User_Setup_BMO.h (the second tab of this sketch) over
//   Documents\Arduino\libraries\TFT_eSPI\User_Setup.h
// If you forget, this sketch stops with a clear error message instead of compiling.
//
// Why this test: with LovyanGFX the screen wakes up (black + 5 squares) but then ignores every
// new drawing, while the ESP32 keeps sending at full speed. TFT_eSPI is written completely
// differently: it waits 150 ms after RESET (as the datasheet asks) and, for this 18-bit screen,
// sends every byte through the standard Arduino SPI library - no DMA, no register tricks.
//   TFT_eSPI draws every step -> the problem is in how LovyanGFX talks to this screen;
//   TFT_eSPI also gets stuck  -> the problem is in the hardware (wires, power or the screen).
//
// What you should see (the Serial Monitor at 115200 prints each step as it starts):
//   STEP 1  black, filling from top to bottom (about 4 s)
//   STEP 2  5 squares: WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA
//           bottom-right, ORANGE centre, and the word TOP at the top (3 s)
//   STEP 3  a RED band across the middle (3 s)
//   STEP 4  simple face: mint background, dark eyes with white dots, pink cheeks, smile (5 s)
//   STEP 5  smooth face drawn from top to bottom (about 4 s) - it stays
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <math.h>

// Stop with a clear message if TFT_eSPI is not set up for this robot.
#if !defined(ILI9488_DRIVER) || !defined(USE_HSPI_PORT) || TFT_CS != 47 || TFT_DC != 2 || TFT_RST != 1 || \
    TFT_MOSI != 11 || TFT_SCLK != 12
#error "TFT_eSPI is not set up for this robot: copy User_Setup_BMO.h over libraries/TFT_eSPI/User_Setup.h"
#endif

// ---------------- settings ----------------
// Orientation byte proven with LovyanGFX (white square top-left, upright). TFT_eSPI's own
// landscape setting is a mirror image of it on this screen. 0 = use TFT_eSPI's rotation 1.
#define MADCTL_OVERRIDE 0xB8

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

TFT_eSPI tft;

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

// ---------------- steps ----------------

uint32_t gStart = 0;
void stepLine(const char* text) {
  Serial.printf("[%5.1f s] %s\n", (millis() - gStart) / 1000.0f, text);
}

uint16_t c565(uint8_t r, uint8_t g, uint8_t b) { return tft.color565(r, g, b); }

void stepSquares() {
  const int s = 64, m = 16;
  uint32_t t0 = millis();
  tft.fillRect(m, m, s, s, c565(255, 255, 255));
  tft.fillRect(kW - m - s, m, s, s, c565(255, 255, 0));
  tft.fillRect(m, kH - m - s, s, s, c565(0, 255, 255));
  tft.fillRect(kW - m - s, kH - m - s, s, s, c565(255, 0, 255));
  tft.fillRect((kW - s) / 2, (kH - s) / 2, s, s, c565(255, 160, 0));
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.drawString("TOP", kW / 2, 10, 4);
  Serial.printf("          squares drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

// Simple face from filled shapes only. The smile is a row of small circles along an arc.
void stepSimpleFace() {
  const int cx = kW / 2;
  const uint16_t ink = c565(22, 32, 40), shine = TFT_WHITE, cheek = c565(255, 140, 160);
  uint32_t t0 = millis();
  tft.fillScreen(c565(120, 220, 180));
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 92;
    tft.fillRoundRect(ex - 32, 80, 64, 96, 32, ink);  // eye
    tft.fillCircle(ex + 11, 104, 12, shine);          // big white dot
    tft.fillCircle(ex - 12, 150, 6, shine);           // small white dot
    tft.fillEllipse(cx + side * 150, 204, 34, 18, cheek);
  }
  for (int a = 35; a <= 145; a += 2) {  // smile: angle 0 = right, 90 = straight down
    float r = a * (float)M_PI / 180.0f;
    tft.fillCircle(cx + (int)lroundf(66 * cosf(r)), 176 + (int)lroundf(66 * sinf(r)), 7, ink);
  }
  Serial.printf("          simple face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

void stepSmoothFace() {
  static uint8_t raw[kW * 3];
  uint32_t t0 = millis();
  tft.startWrite();
  for (int row = 0; row < kH; row++) {
    renderFaceRow(row, raw, false, false);
    tft.setAddrWindow(0, row, kW, 1);
    for (int i = 0; i < kW; i++) tft.pushColor(c565(raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]));
  }
  tft.endWrite();
  Serial.printf("          smooth face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face TFT_eSPI 1.0 - ILI9488, %d MHz, orientation byte %02X\n",
                (int)(SPI_FREQUENCY / 1000000), MADCTL_OVERRIDE);
  gStart = millis();

  stepLine("start-up (RESET, 150 ms wait, ILI9488 start-up list)");
  tft.init();
  tft.setRotation(1);  // 480 x 320 landscape
  if (MADCTL_OVERRIDE) {
    tft.writecommand(0x36);  // MADCTL: orientation
    tft.writedata(MADCTL_OVERRIDE);
  }
  Serial.printf("          size %d x %d (must be 480 x 320)\n", (int)tft.width(), (int)tft.height());

  stepLine("STEP 1: BLACK, filling from top to bottom (about 4 s)");
  tft.fillScreen(TFT_BLACK);

  stepLine("STEP 2: 5 squares + the word TOP at the top (3 s)");
  stepSquares();
  delay(3000);

  stepLine("STEP 3: a RED band across the middle (3 s)");
  tft.fillRect(0, 120, kW, 80, TFT_RED);
  delay(3000);

  stepLine("STEP 4: simple face on mint (5 s)");
  stepSimpleFace();
  delay(5000);

  stepLine("STEP 5: smooth face, top to bottom (stays)");
  stepSmoothFace();

  stepLine("Done.");
  Serial.println("Tell Claude yes or no for each, plus this Serial text:");
  Serial.println("  STEP 1 black?  STEP 2 squares + TOP readable?  STEP 3 red band?  STEP 4 simple face?  STEP 5 smooth face?");
}

void loop() { delay(1000); }
