// Robot face 5.2 (LovyanGFX + ILI9488) - a full 480 x 320 face on the 3.5" SPI screen.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (Library Manager: "LovyanGFX").
//
// What we know (confirmed on the hardware):
//   * The chip is an ILI9488 (ID 548066).
//   * 5.0: waiting 150 ms after RESET before Sleep Out (the datasheet needs 120 ms; LovyanGFX
//     1.3.1 waits 64 ms) fixed the white screen: black + 5 squares appear, the right way up
//     in rotation 3.
//   * 5.1 (DMA off): the Serial Monitor shows the ESP32 sent BOTH faces at full speed
//     (4.2 s + 4.0 s), yet the screen kept showing the squares. The screen stayed awake and
//     kept its picture, but stopped taking new drawings right after the squares. The last chunk
//     of the orange square came out in the wrong colour, which suggests a corrupted transfer at
//     that moment.
// What 5.2 tests: does a RESET bring the screen back?
//   Stage 2 (simple face) runs exactly as in 5.1, without any reset. Then the sketch pulses the
//   RESET pin, runs the start-up commands again (without clearing, so it is quick) and draws the
//   smooth face.
//     smooth face appears  -> the screen gets stuck after a while and a reset frees it;
//     still the squares    -> the problem is somewhere else (send the Serial Monitor text).
//
// What you should see (Serial Monitor at 115200 shows the same steps):
//   STAGE 1  black, then 5 squares for 3 s
//   STAGE 2  simple face on a mint background, 6 s (5.1 never showed it - it may not show again)
//   STAGE 3  a short WHITE flash (the reset), then the smooth face drawn from top to bottom
//            in about 4 s - it stays.
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ---------------- settings ----------------
#define SPI_MHZ 1         // the speed that drew correct shapes; raise it only after the face works
#define ROTATION 3        // 3 = upright here (1 was upside down). Face upside down? change to 1.
#define SWAP_RB 0         // 1 = red and blue swapped (pink cheeks look blue)
#define STRIP_ROWS 10     // big areas are sent in strips of 10 rows
#define START_WAIT_MS 150 // datasheet minimum before Sleep Out is 120 ms after RESET

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- ILI9488 with the datasheet's start-up timing ----------------
// LovyanGFX's init() runs getInitCommands(0), (1), (2)... until one returns nullptr.
// List 0 only waits, list 1 is LovyanGFX's own ILI9488 list (unchanged), list 2 wakes again.
class Panel_ILI9488_Timed : public lgfx::Panel_ILI9488 {
 protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t waitFirst[] = {
        CMD_NOP, 0 + CMD_INIT_DELAY, START_WAIT_MS,  // do nothing, then wait 150 ms
        0xFF, 0xFF};
    static constexpr uint8_t wakeAgain[] = {
        CMD_SLPOUT, 0 + CMD_INIT_DELAY, 150,  // Sleep Out again (no effect if already awake)
        CMD_DISPON, 0 + CMD_INIT_DELAY, 50,   // Display On again
        0xFF, 0xFF};
    switch (listno) {
      case 0: return waitFirst;
      case 1: return lgfx::Panel_ILI9488::getInitCommands(0);
      case 2: return wakeAgain;
      default: return nullptr;
    }
  }
};

// ---------------- screen: same bus settings as the test that drew correct shapes ----------------
class LGFX : public lgfx::LGFX_Device {
  Panel_ILI9488_Timed _panel;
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
      b.dma_channel = 0;  // DMA OFF: pictures go out like the fills that worked (5.0 used DMA)
      b.pin_sclk = 12;  // SCK
      b.pin_mosi = 11;  // SDI / MOSI
      b.pin_miso = -1;  // not used: this sketch never reads from the screen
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

// ---------------- stages ----------------

uint32_t col(uint8_t r, uint8_t g, uint8_t b) {
  return SWAP_RB ? tft.color888(b, g, r) : tft.color888(r, g, b);
}

// Filled rectangle, sent in strips of STRIP_ROWS rows.
void rectF(int x, int y, int w, int h, uint32_t c) {
  for (int yy = y; yy < y + h; yy += STRIP_ROWS) {
    int rows = (y + h - yy) < STRIP_ROWS ? (y + h - yy) : STRIP_ROWS;
    tft.fillRect(x, yy, w, rows, c);
  }
}

void stage1Squares() {
  Serial.println("STAGE 1: black, then 5 squares (stays 3 s):");
  Serial.println("  WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  const int s = 64, m = 16;
  uint32_t t0 = millis();
  rectF(0, 0, kW, kH, col(0, 0, 0));
  rectF(m, m, s, s, col(255, 255, 255));
  rectF(kW - m - s, m, s, s, col(255, 255, 0));
  rectF(m, kH - m - s, s, s, col(0, 255, 255));
  rectF(kW - m - s, kH - m - s, s, s, col(255, 0, 255));
  rectF((kW - s) / 2, (kH - s) / 2, s, s, col(255, 160, 0));
  Serial.printf("  drawn in %lu ms\n", (unsigned long)(millis() - t0));
  delay(3000);
}

// Simple face: only filled shapes, so it uses the same fill path as the squares.
void stage2SimpleFace() {
  Serial.println("STAGE 2: simple face from filled shapes (stays 6 s)");
  uint32_t t0 = millis();
  const int cx = kW / 2;
  rectF(0, 0, kW, kH, col(120, 220, 180));  // mint background, in strips
  const uint32_t ink = col(22, 32, 40), shine = col(255, 255, 255), cheek = col(255, 140, 160);
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 92;
    tft.fillRoundRect(ex - 32, 80, 64, 96, 32, ink);  // eye
    tft.fillCircle(ex + 11, 104, 12, shine);          // big white dot
    tft.fillCircle(ex - 12, 150, 6, shine);           // small white dot
    tft.fillEllipse(cx + side * 150, 204, 34, 18, cheek);
  }
  tft.fillArc(cx, 176, 59, 73, 35, 145, ink);  // smile (angles: 0 = right, clockwise)
  Serial.printf("  drawn in %lu ms\n", (unsigned long)(millis() - t0));
  delay(6000);
}

void stage3SmoothFace() {
  Serial.println("STAGE 3: smooth face (a picture), drawn from top to bottom (about 4 s at 1 MHz)");
  uint32_t t0 = millis();
  static uint8_t raw[kW * 3];
  static lgfx::rgb888_t strip[kW * STRIP_ROWS];
  for (int y0 = 0; y0 < kH; y0 += STRIP_ROWS) {
    for (int r = 0; r < STRIP_ROWS; r++) {
      renderFaceRow(y0 + r, raw, false, false);
      for (int i = 0; i < kW; i++) {
        uint8_t R = raw[i * 3], G = raw[i * 3 + 1], B = raw[i * 3 + 2];
        strip[r * kW + i] = SWAP_RB ? lgfx::rgb888_t(B, G, R) : lgfx::rgb888_t(R, G, B);
      }
    }
    tft.pushImage(0, y0, kW, STRIP_ROWS, strip);
  }
  Serial.printf("  smooth face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

// Pulse the screen's RESET pin, then run the start-up commands again (with the 150 ms wait),
// without clearing the screen. The screen goes white for a moment while it restarts.
void resetScreen() {
  Serial.println("RESET: pulsing the screen's RESET pin and starting it again (short white flash)");
  uint32_t t0 = millis();
  pinMode(1, OUTPUT);
  digitalWrite(1, LOW);   // RESET low
  delay(20);
  digitalWrite(1, HIGH);  // RESET released
  delay(150);             // datasheet: no Sleep Out within 120 ms of RESET
  bool ok = tft.init_without_reset(false);  // start-up list (waits 150 ms again), no clear
  tft.setRotation(ROTATION);
  Serial.printf("  restart %s in %lu ms\n", ok ? "ok" : "FAILED", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face 5.2 - ILI9488, start-up timing fix, DMA off, reset test, SPI2, %d MHz, rotation %d\n",
                SPI_MHZ, ROTATION);
  uint32_t t0 = millis();
  bool ok = tft.init();
  tft.setRotation(ROTATION);
  Serial.printf("init: %s in %lu ms (must be more than 600 ms), size %d x %d (must be 480 x 320)\n",
                ok ? "ok" : "FAILED", (unsigned long)(millis() - t0), (int)tft.width(), (int)tft.height());
  stage1Squares();
  stage2SimpleFace();  // same as 5.1, no reset
  resetScreen();       // new in 5.2
  stage3SmoothFace();
  Serial.println("Done. The smooth face should stay on the screen.");
  Serial.println("Tell Claude, with a photo of the end:");
  Serial.println("  1) Stage 2: did the simple face on mint appear, or did the squares stay?");
  Serial.println("  2) Stage 3: after the white flash, did the smooth face appear?");
}

void loop() { delay(1000); }
