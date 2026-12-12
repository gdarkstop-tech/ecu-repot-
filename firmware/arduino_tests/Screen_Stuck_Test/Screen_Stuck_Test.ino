// Screen stuck test 1.0 (was Robot face 5.3) - LovyanGFX + ILI9488 diagnostic.
// Use it if the screen ever stops taking new drawings again. Result on 2026-12-12: all steps
// ran and the smooth face appeared at the end.
// ESP32-S3 N16R8, Arduino IDE. Needs the LovyanGFX library (Library Manager: "LovyanGFX").
//
// What we know (confirmed on the hardware):
//   * The chip is an ILI9488 (ID 548066).
//   * Waiting 150 ms after RESET before Sleep Out fixed the white screen (5.0): black + 5 squares
//     appear, the right way up in rotation 3.
//   * 5.1 and 5.2: the ESP32 sends everything at full speed (Serial log), but after the squares
//     the screen keeps showing them and ignores new drawings. In 5.2 a RESET + restart before the
//     face did not help either.
// What 5.3 checks, one big visible step at a time:
//   After a RESET pulse with nothing else sent, a working ILI9488 turns WHITE (datasheet: reset
//   blanks the display and puts it to sleep). So:
//     STEP 2 white?  -> the RESET wire reaches the chip (check while everything works)
//     STEP 4 red?    -> drawing still works after the squares
//     STEP 5 white?  -> the chip still reacts to RESET after it got stuck
//   If STEP 5 stays on the squares, the chip itself has stopped (power or a frozen chip), not
//   just the data link. If STEP 5 goes white, the chip is alive and only the data link is stuck.
//
// What you should see (the Serial Monitor at 115200 prints each step as it starts):
//   STEP 1  black, filling from top to bottom (about 4 s)
//   STEP 2  RESET, nothing else sent for 5 s  -> WHITE
//   STEP 3  black again, then the 5 squares (3 s)
//   STEP 4  a RED band across the middle (4 s)
//   STEP 5  RESET, nothing else sent for 5 s  -> WHITE
//   STEP 6  black again, then the smooth face drawn from top to bottom - it stays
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
 public:
  // LovyanGFX remembers the last drawing window and skips re-sending it. After a RESET the chip
  // has forgotten it, so make the library send the full window again next time.
  void forgetWindow() {
    _xsxe = ~0u;
    _ysye = ~0u;
  }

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
  Panel_ILI9488_Timed* timedPanel() { return &_panel; }
};

LGFX tft;
Panel_ILI9488_Timed* gPanel = nullptr;  // set in setup()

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
  Serial.println("          squares: WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  const int s = 64, m = 16;
  uint32_t t0 = millis();
  rectF(0, 0, kW, kH, col(0, 0, 0));
  rectF(m, m, s, s, col(255, 255, 255));
  rectF(kW - m - s, m, s, s, col(255, 255, 0));
  rectF(m, kH - m - s, s, s, col(0, 255, 255));
  rectF(kW - m - s, kH - m - s, s, s, col(255, 0, 255));
  rectF((kW - s) / 2, (kH - s) / 2, s, s, col(255, 160, 0));
  Serial.printf("          squares drawn in %lu ms\n", (unsigned long)(millis() - t0));
  delay(3000);
}

void stage3SmoothFace() {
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
  Serial.printf("          smooth face drawn in %lu ms\n", (unsigned long)(millis() - t0));
}

uint32_t gStart = 0;
void stepLine(const char* text) {
  Serial.printf("[%5.1f s] %s\n", (millis() - gStart) / 1000.0f, text);
}

// RESET pulse, then send NOTHING for holdMs. A working ILI9488 turns white.
void resetAndHold(uint32_t holdMs) {
  pinMode(1, OUTPUT);
  digitalWrite(1, LOW);
  delay(20);
  digitalWrite(1, HIGH);
  delay(holdMs);
}

// Full start-up again (RESET, 150 ms wait, start-up list, clear to black).
void restartScreen() {
  uint32_t t0 = millis();
  gPanel->forgetWindow();
  bool ok = tft.init();
  tft.setRotation(ROTATION);
  gPanel->forgetWindow();
  Serial.printf("          restart %s in %lu ms\n", ok ? "ok" : "FAILED", (unsigned long)(millis() - t0));
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Screen stuck test 1.0 (was face 5.3), ILI9488, DMA off, SPI2, %d MHz, rotation %d\n", SPI_MHZ,
                ROTATION);
  gPanel = tft.timedPanel();
  gStart = millis();

  stepLine("STEP 1: start-up -> the screen turns BLACK from top to bottom (about 4 s)");
  restartScreen();
  delay(2000);

  stepLine("STEP 2: RESET, nothing else sent for 5 s -> the screen should turn WHITE");
  resetAndHold(5000);

  stepLine("STEP 3: start-up again -> BLACK, then the 5 squares (3 s)");
  restartScreen();
  stage1Squares();

  stepLine("STEP 4: a RED band across the middle (4 s) - does it appear over the squares?");
  {
    uint32_t t0 = millis();
    rectF(0, 120, kW, 80, col(255, 0, 0));
    Serial.printf("          red band sent in %lu ms\n", (unsigned long)(millis() - t0));
  }
  delay(4000);

  stepLine("STEP 5: RESET, nothing else sent for 5 s -> WHITE again, or do the squares stay?");
  resetAndHold(5000);

  stepLine("STEP 6: start-up again -> BLACK, then the smooth face from top to bottom (stays)");
  restartScreen();
  stage3SmoothFace();

  stepLine("Done.");
  Serial.println("Tell Claude yes or no for each, plus this Serial text:");
  Serial.println("  STEP 2 white?   STEP 4 red band?   STEP 5 white?   STEP 6 face?");
}

void loop() { delay(1000); }
