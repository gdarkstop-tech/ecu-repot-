// Robot face - flat 1.5 (LovyanGFX + ILI9488). A flat-colour cartoon face that blinks, looks
// around, changes expression and reacts to the Serial Monitor and to the BOOT button.
// ESP32-S3 N16R8, Arduino IDE, LovyanGFX 1.3.1 (Library Manager: "LovyanGFX").
//
// Why flat colours: on this wiring some bits get corrupted on the way to the screen (confirmed
// by the photos of the animated sketch). The smooth, photo-like face needs every pixel sent as a
// picture, so one bad bit scrambled whole blocks. This face is drawn differently:
//   * only 5 flat colours (mint, black, white, pink, tongue red), no gradients;
//   * the screen is drawn as short runs of one colour (fillRect), and when something moves,
//     ONLY the pixels whose colour changes are sent (a blink sends just the rows of the eye
//     being covered or uncovered);
//   * every run is its own transfer with its own drawing window, and the chip select is pulsed
//     between windows, so a corrupted bit can damage at most one short run;
//   * a 4-row band of the face is repainted every 300 ms (whole screen every ~24 s) and the
//     screen settings are re-sent every 5 s, so any damage repairs itself.
// 1.1: on the hardware, 1.0 slowly filled with coloured lines and froze after a lot of movement.
//   So every AUTO_RESTART_MS (60 s) the screen is restarted and the face painted again.
// 1.2: 1.1's quick restart (RESET pulse without the library's own start-up) was never proven and
//   the screen ended up white. 1.2 uses the full start-up that works at every boot instead:
//   white flash, mint fill from top to bottom (~4 s), then the face. A screen that stayed white
//   is retried at the next restart. This keeps the face usable; the cause (bits corrupted on
//   the wires) is still there.
// 1.3: 1.2 ran best so far (smooth, fast), but lines still came after a long time, and the
//   minute restart is a short freeze. A corrupted byte can also land in one of the screen's
//   settings (voltages, timing), which repainting cannot fix. So every 2 s ALL the start-up
//   settings are sent again with the same values (invisible), and the full restart only runs
//   every 2 minutes.
// 1.4: lines still came with 1.3. Adds "drive N" to test how hard the ESP32 drives the screen's
//   signal pins (0 gentlest .. 3 strongest, 2 = ESP32 default) without re-uploading. On long
//   wires, strong edges can ring and add false clock pulses; gentler edges ring less.
// 1.5: the user's video shows one-pixel lines and pieces of the eyes drawn in the WRONG PLACE:
//   the "where to draw" numbers (the window) got corrupted on the wires, so a run landed
//   elsewhere. Now every window is sent twice (WINDOW_TWICE): if the first copy is corrupted,
//   the second, correct copy replaces it before any pixel is written. ~10 % slower.
// Screen settings are the proven ones: ILI9488, SPI2, 1 MHz, mode 0, DMA off, rotation 3,
// 150 ms wait after RESET + a second wake-up; pins SCK 12, MOSI 11, DC 2, CS 47, RESET 1.
//
// Serial Monitor (115200, line ending "Newline"), type a letter then Enter:
//   b blink   w wink   h happy   s surprised   d sad   z sleep / wake   n normal
//   4 look left   6 look right   8 look up   2 down   5 ahead   m idle animation on/off
//   f repaint the whole face   x restart the screen   ? help
//   speed 2    restart the screen at 2 MHz (1..40) - only after 1 MHz looks clean
//   drive 0    signal pin strength 0..3 (2 = default); the screen restarts with it
// BOOT button on the ESP32 board: poke - surprised, then happy (wakes it up if asleep).
//
// Power order: USB first, then the battery, then press RST/EN on the ESP32.
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>
#include "driver/gpio.h"

// ---------------- settings ----------------
#define INIT_MHZ 1         // start-up speed (proven)
#define ANIM_MHZ 1         // drawing speed (proven); try "speed 2" etc. later
#define ROTATION 3         // 3 = upright on this screen
#define START_WAIT_MS 150  // datasheet minimum before Sleep Out is 120 ms after RESET
#define POKE_PIN 0         // BOOT button on the ESP32 board (pressed = LOW); -1 = off
#define SD_CS_PIN 10       // microSD chip select, held HIGH so a card ignores the screen traffic
#define HEAL 1             // 1 = repaint a band every HEAL_EVERY_MS and re-send settings
#define HEAL_BAND_ROWS 4
#define HEAL_EVERY_MS 300
#define REASSERT_EVERY_MS 2000    // all screen settings sent again this often (invisible)
#define AUTO_RESTART_MS 120000    // full restart + repaint this often (a ~4 s pause); 0 = off
#define WINDOW_TWICE 1            // 1 = send every drawing window twice (see the top of this file)

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- the face model (plain C++, no Arduino calls) ----------------
// (All types come before the first function: the Arduino IDE puts function declarations there.)

const int kW = 480, kH = 320;

enum Paint : uint8_t { P_BG = 0, P_INK, P_WHITE, P_CHEEK, P_TONGUE, P_COUNT };
const uint8_t kPalette[P_COUNT][3] = {
    {124, 220, 178},  // mint background
    {22, 32, 40},     // eyes and mouth
    {255, 255, 255},  // eye highlights
    {255, 150, 170},  // cheeks
    {236, 96, 120},   // tongue
};

enum EyeKind : uint8_t { EYE_ROUND = 0, EYE_HAPPY };
enum MouthKind : uint8_t { MOUTH_SMILE = 0, MOUTH_BIG, MOUTH_SMALL, MOUTH_O, MOUTH_FROWN };

struct FaceModel {
  int8_t gx, gy;    // where the eyes look (pixels)
  uint8_t lid[2];   // rows of each eye hidden from the top (0 = open); [0] = left as you look
  uint8_t big;      // 1 = bigger eyes (surprised)
  EyeKind eyes;
  MouthKind mouth;
};

struct Box {
  int x0, y0, x1, y1;  // x1, y1 exclusive
};

struct ArcShape {
  float cx, cy, R, th, ha;
  bool above;  // true: arc above the centre (frown, happy eye); false: below (smile)
};

const FaceModel kOpenFace = {0, 0, {0, 0}, 0, EYE_ROUND, MOUTH_SMILE};

static inline float eyeHalfW(const FaceModel& m) { return m.big ? 37.f : 32.f; }
static inline float eyeHalfH(const FaceModel& m) { return m.big ? 55.f : 48.f; }
static inline float eyeCX(const FaceModel& m, int side) { return kW * 0.5f + (side ? 92.f : -92.f) + m.gx; }
static inline float eyeCY(const FaceModel& m) { return 128.f + m.gy; }
// lid rows that hide the whole eye; a closed eye is then drawn as a curved line
static inline uint8_t closedLid(const FaceModel& m) { return (uint8_t)(2 * eyeHalfH(m)); }

static ArcShape happyArc(const FaceModel& m, int side) { return {eyeCX(m, side), eyeCY(m) + 14.f, 30.f, 13.f, 1.05f, true}; }
static ArcShape closedArc(const FaceModel& m, int side) {
  return {eyeCX(m, side), eyeCY(m) + eyeHalfH(m) - 34.f, 26.f, 7.f, 1.05f, false};
}

static ArcShape mouthArc(MouthKind k) {
  switch (k) {
    case MOUTH_BIG: return {240.f, 170.f, 72.f, 16.f, 1.15f, false};
    case MOUTH_SMALL: return {240.f, 196.f, 40.f, 12.f, 0.70f, false};
    case MOUTH_FROWN: return {240.f, 262.f, 46.f, 13.f, 0.85f, true};
    default: return {240.f, 176.f, 66.f, 14.f, 0.96f, false};  // smile
  }
}

static inline bool inCircle(float px, float py, float cx, float cy, float r) {
  float dx = px - cx, dy = py - cy;
  return dx * dx + dy * dy <= r * r;
}

static inline bool inEllipse(float px, float py, float cx, float cy, float rx, float ry) {
  float dx = (px - cx) / rx, dy = (py - cy) / ry;
  return dx * dx + dy * dy <= 1.f;
}

// Capsule standing upright: half width hw (= corner radius), half height hh.
static inline bool inPill(float px, float py, float cx, float cy, float hw, float hh) {
  float dx = fabsf(px - cx), dy = fabsf(py - cy);
  if (dx > hw) return false;
  float straight = hh - hw;
  if (dy <= straight) return true;
  float ddy = dy - straight;
  return dx * dx + ddy * ddy <= hw * hw;
}

// Thick arc with round ends.
static bool inArc(float px, float py, const ArcShape& a) {
  float vx = px - a.cx, vy = a.above ? a.cy - py : py - a.cy;
  float len = sqrtf(vx * vx + vy * vy), half = a.th * 0.5f;
  if (vy > 0 && vy >= len * cosf(a.ha)) return fabsf(len - a.R) <= half;
  float ex = fabsf(vx) - a.R * sinf(a.ha), ey = vy - a.R * cosf(a.ha);
  return ex * ex + ey * ey <= half * half;
}

static Box arcBox(const ArcShape& a) {
  float halfW = a.R * sinf(a.ha) + a.th * 0.5f + 1.f;
  float nearY = a.R * cosf(a.ha) - a.th * 0.5f - 1.f, farY = a.R + a.th * 0.5f + 1.f;
  if (a.above) return {(int)floorf(a.cx - halfW), (int)floorf(a.cy - farY), (int)ceilf(a.cx + halfW), (int)ceilf(a.cy - nearY)};
  return {(int)floorf(a.cx - halfW), (int)floorf(a.cy + nearY), (int)ceilf(a.cx + halfW), (int)ceilf(a.cy + farY)};
}

Box eyeBox(const FaceModel& m, int side) {
  if (m.eyes == EYE_HAPPY) return arcBox(happyArc(m, side));
  float cx = eyeCX(m, side), cy = eyeCY(m), hw = eyeHalfW(m), hh = eyeHalfH(m);
  return {(int)floorf(cx - hw - 1), (int)floorf(cy - hh - 1), (int)ceilf(cx + hw + 1), (int)ceilf(cy + hh + 1)};
}

Box mouthBox(MouthKind k) {
  if (k == MOUTH_O) return {240 - 19, 224 - 23, 240 + 20, 224 + 24};
  return arcBox(mouthArc(k));
}

// The colour of one screen pixel for a face model.
uint8_t paintAt(const FaceModel& m, int x, int y) {
  float px = x + 0.5f, py = y + 0.5f;
  // eyes
  for (int side = 0; side < 2; side++) {
    float cx = eyeCX(m, side), cy = eyeCY(m);
    if (m.eyes == EYE_HAPPY) {
      if (fabsf(px - cx) < 45.f && py > cy - 40.f && py < cy + 10.f && inArc(px, py, happyArc(m, side))) return P_INK;
      continue;
    }
    float hw = eyeHalfW(m), hh = eyeHalfH(m);
    if (fabsf(px - cx) > hw || fabsf(py - cy) > hh) continue;
    if (m.lid[side] >= closedLid(m)) {  // closed: a curved line
      if (inArc(px, py, closedArc(m, side))) return P_INK;
      continue;
    }
    if (py < cy - hh + m.lid[side]) continue;  // hidden by the closing lid
    if (!inPill(px, py, cx, cy, hw, hh)) continue;
    float s = hw / 32.f;
    if (m.lid[side] == 0 &&  // highlights only on a fully open eye
        (inCircle(px, py, cx + 11.f * s, cy - 24.f * s, 12.f * s) || inCircle(px, py, cx - 12.f * s, cy + 22.f * s, 6.f * s)))
      return P_WHITE;
    return P_INK;
  }
  // mouth
  if (m.mouth == MOUTH_O) {
    if (inEllipse(px, py, 240.f, 224.f, 18.f, 22.f)) return inEllipse(px, py, 240.f, 235.f, 11.f, 7.f) ? P_TONGUE : P_INK;
  } else if (py > 120.f && py < 260.f && fabsf(px - 240.f) < 90.f && inArc(px, py, mouthArc(m.mouth))) {
    return P_INK;
  }
  // cheeks
  if (py > 185.f && py < 223.f) {
    if (inEllipse(px, py, 90.f, 204.f, 34.f, 18.f) || inEllipse(px, py, 390.f, 204.f, 34.f, 18.f)) return P_CHEEK;
  }
  return P_BG;
}
// ---------------- end of the face model ----------------

// ---------------- screen ----------------
class Panel_ILI9488_Timed : public lgfx::Panel_ILI9488 {
 public:
  // Every drawing window: finish the last transfer, pulse chip select (the chip restarts its
  // serial input, so a slipped bit cannot run on into the next block), and always send the full
  // window (LovyanGFX would otherwise skip a window it thinks is unchanged).
  void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override {
    _bus->wait();
    cs_control(true);
    delayMicroseconds(1);
    cs_control(false);
    _xsxe = ~0u;
    _ysye = ~0u;
    lgfx::Panel_ILI9488::setWindow(xs, ys, xe, ye);
    if (WINDOW_TWICE) {  // the second, clean copy replaces a corrupted first one
      _bus->wait();
      _xsxe = ~0u;
      _ysye = ~0u;
      lgfx::Panel_ILI9488::setWindow(xs, ys, xe, ye);
    }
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

class LGFX : public lgfx::LGFX_Device {
  Panel_ILI9488_Timed _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto b = _bus.config();
      b.spi_host = SPI2_HOST;
      b.spi_mode = 0;
      b.freq_write = INIT_MHZ * 1000000;
      b.freq_read = INIT_MHZ * 1000000;
      b.spi_3wire = false;
      b.use_lock = true;
      b.dma_channel = 0;  // DMA off (proven)
      b.pin_sclk = 12;    // SCK
      b.pin_mosi = 11;    // SDI / MOSI
      b.pin_miso = -1;    // not used
      b.pin_dc = 2;       // DC / RS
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

  // New SPI speed for the next transfers (call outside startWrite/endWrite).
  void setSpeedMHz(int mhz) {
    auto b = _bus.config();
    b.freq_write = (uint32_t)mhz * 1000000u;
    b.freq_read = (uint32_t)mhz * 1000000u;
    _bus.config(b);  // LovyanGFX recomputes the clock divider at the next transfer
  }
};

LGFX tft;
uint32_t gColour[P_COUNT];  // palette in the library's colour format
int gSpeedMHz = ANIM_MHZ;
int gDrive = 2;                // signal pin strength 0..3 (2 = ESP32 default)
FaceModel gShown = kOpenFace;  // what is on the screen now

// ---------------- painting ----------------

static inline void runOut(int x, int y, int len, uint8_t paint) { tft.fillRect(x, y, len, 1, gColour[paint]); }

// Paints every pixel of the box with the model's colours (runs of one colour).
void paintFull(const FaceModel& m, Box b) {
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > kW) b.x1 = kW;
  if (b.y1 > kH) b.y1 = kH;
  for (int y = b.y0; y < b.y1; y++) {
    int start = b.x0;
    uint8_t cur = paintAt(m, b.x0, y);
    for (int x = b.x0 + 1; x <= b.x1; x++) {
      uint8_t p = (x < b.x1) ? paintAt(m, x, y) : 255;
      if (p != cur) {
        runOut(start, y, x - start, cur);
        start = x;
        cur = p;
      }
    }
  }
}

// Paints only the pixels of the box whose colour differs between the two models.
// from == nullptr means the screen shows plain background there.
void paintChanges(const FaceModel* from, const FaceModel& to, Box b) {
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > kW) b.x1 = kW;
  if (b.y1 > kH) b.y1 = kH;
  for (int y = b.y0; y < b.y1; y++) {
    int start = -1;
    uint8_t cur = 0;
    for (int x = b.x0; x <= b.x1; x++) {
      bool changed = false;
      uint8_t p = 0;
      if (x < b.x1) {
        p = paintAt(to, x, y);
        uint8_t was = from ? paintAt(*from, x, y) : (uint8_t)P_BG;
        changed = (p != was);
      }
      if (start >= 0 && (!changed || p != cur)) {  // end of a run
        runOut(start, y, x - start, cur);
        start = -1;
      }
      if (changed && start < 0) {
        start = x;
        cur = p;
      }
    }
  }
}

static inline Box unite(const Box& a, const Box& b) {
  return {a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}

// Brings the screen from gShown to the new model, sending only changed pixels.
void showModel(const FaceModel& m) {
  const FaceModel& o = gShown;
  bool eyesMoved = o.gx != m.gx || o.gy != m.gy || o.big != m.big || o.eyes != m.eyes;
  for (int side = 0; side < 2; side++) {
    if (eyesMoved || o.lid[side] != m.lid[side]) paintChanges(&o, m, unite(eyeBox(o, side), eyeBox(m, side)));
  }
  if (o.mouth != m.mouth) paintChanges(&o, m, unite(mouthBox(o.mouth), mouthBox(m.mouth)));
  gShown = m;
}

// The whole face on a screen that shows plain background (after start-up).
void paintFaceOnBackground(const FaceModel& m) {
  uint32_t t0 = millis();
  for (int side = 0; side < 2; side++) paintChanges(nullptr, m, eyeBox(m, side));
  paintChanges(nullptr, m, mouthBox(m.mouth));
  paintChanges(nullptr, m, {50, 180, 130, 228});   // left cheek
  paintChanges(nullptr, m, {350, 180, 430, 228});  // right cheek
  gShown = m;
  Serial.printf("face painted in %lu ms at %d MHz\n", (unsigned long)(millis() - t0), gSpeedMHz);
}

// Repaints one thin band of the whole screen per call (self-healing).
void healStep(uint32_t now) {
  static uint32_t last = 0;
  static int band = 0;
  if (now - last < HEAL_EVERY_MS) return;
  last = now;
  int y0 = band * HEAL_BAND_ROWS;
  paintFull(gShown, {0, y0, kW, y0 + HEAL_BAND_ROWS});
  band = (band + 1) % (kH / HEAL_BAND_ROWS);
}

// Sends all the screen's settings again (same values as LovyanGFX 1.3.1's ILI9488 start-up list),
// in case a corrupted byte changed one of them. Nothing changes on the screen.
void reassertSettings(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < REASSERT_EVERY_MS) return;
  last = now;
  static const uint8_t kSettings[] = {
      0xC0, 2, 0x17, 0x15,              // power control 1
      0xC1, 1, 0x41,                    // power control 2
      0xC5, 3, 0x00, 0x12, 0x80,        // VCOM
      0xB1, 1, 0xA0,                    // frame rate
      0xB4, 1, 0x02,                    // inversion control
      0xB6, 3, 0x02, 0x22, 0x3B,        // display function control
      0xB7, 1, 0xC6,                    // entry mode
      0xF7, 4, 0xA9, 0x51, 0x2C, 0x82,  // adjust control 3
      0x13, 0,                          // normal display mode on
      0x38, 0,                          // idle mode off
      0x20, 0,                          // inversion off
      0x29, 0,                          // display on
  };
  tft.setRotation(ROTATION);  // orientation (MADCTL) and colour format (COLMOD)
  tft.startWrite();
  for (size_t i = 0; i < sizeof(kSettings);) {
    tft.writeCommand(kSettings[i++]);
    for (uint8_t n = kSettings[i++]; n > 0; n--) tft.writeData(kSettings[i++]);
  }
  tft.endWrite();
}

// Strength of the screen's signal pins (SCK, MOSI, DC, CS, RESET).
void applyDrive(int level) {
  static const gpio_drive_cap_t kCaps[] = {GPIO_DRIVE_CAP_0, GPIO_DRIVE_CAP_1, GPIO_DRIVE_CAP_2, GPIO_DRIVE_CAP_3};
  const gpio_num_t pins[] = {GPIO_NUM_12, GPIO_NUM_11, GPIO_NUM_2, GPIO_NUM_47, GPIO_NUM_1};
  for (gpio_num_t p : pins) gpio_set_drive_capability(p, kCaps[level & 3]);
}

// Restart: RESET, 150 ms wait, start-up list, clear to the background colour (~4 s at 1 MHz).
void restartScreen() {
  tft.setSpeedMHz(INIT_MHZ);
  applyDrive(gDrive);
  uint32_t t0 = millis();
  tft.setBaseColor(gColour[P_BG]);  // the start-up clear paints mint directly
  bool ok = tft.init();
  tft.setRotation(ROTATION);
  tft.setSpeedMHz(gSpeedMHz);
  tft.startWrite();  // first transfer at the new speed (the library sets its pins up again)
  tft.endWrite();
  applyDrive(gDrive);
  Serial.printf("screen start-up %s in %lu ms, %d MHz, drive %d\n", ok ? "ok" : "FAILED",
                (unsigned long)(millis() - t0), gSpeedMHz, gDrive);
}

// Full restart (the proven start-up used at every boot), then the face on the mint screen.
void autoRestart(const FaceModel& m) {
  static uint32_t count = 0;
  uint32_t t0 = millis();
  restartScreen();
  for (int side = 0; side < 2; side++) paintChanges(nullptr, m, eyeBox(m, side));
  paintChanges(nullptr, m, mouthBox(m.mouth));
  paintChanges(nullptr, m, {50, 180, 130, 228});   // left cheek
  paintChanges(nullptr, m, {350, 180, 430, 228});  // right cheek
  gShown = m;
  Serial.printf("auto refresh #%lu: screen restarted and face painted in %lu ms\n", (unsigned long)++count,
                (unsigned long)(millis() - t0));
}

// ---------------- behaviour: idle life, expressions, reactions ----------------

enum Expr : uint8_t { EX_NORMAL = 0, EX_HAPPY, EX_SURPRISED, EX_SAD, EX_NONE };
const char* const kExprName[] = {"normal", "happy", "surprised", "sad"};

struct Life {
  Expr expr = EX_NORMAL;
  uint32_t exprUntil = 0;  // 0 = stays
  Expr after = EX_NONE;    // expression to show when this one ends
  uint32_t afterMs = 0;
  bool sleeping = false;
  bool idle = true;
  bool blinking = false;
  uint32_t blinkT0 = 0;
  int8_t blinkEye = -1;  // -1 both eyes, 0 / 1 = wink
  uint16_t closedMs = 60;
  uint8_t blinksLeft = 0;
  uint32_t nextBlink = 0;
  float gx = 0, gy = 0, tx = 0, ty = 0;
  uint32_t gazeBackAt = 0, nextGlance = 0;
  uint32_t lastMs = 0;
} life;

static float clamp01(float t) { return t < 0 ? 0 : (t > 1 ? 1 : t); }

void startBlink(uint32_t now, int8_t eye, uint16_t closedMs, uint8_t extra) {
  life.blinking = true;
  life.blinkT0 = now;
  life.blinkEye = eye;
  life.closedMs = closedMs;
  life.blinksLeft = extra;
}

// How closed the running blink is: 0 = open .. 1 = closed.
float blinkClosed(uint32_t now) {
  if (!life.blinking) return 0.f;
  const float closeMs = 80, openMs = 110;
  float t = (float)(now - life.blinkT0);
  if (t < closeMs) return clamp01(t / closeMs);
  t -= closeMs;
  if (t < life.closedMs) return 1.f;
  t -= life.closedMs;
  if (t < openMs) return 1.f - clamp01(t / openMs);
  if (life.blinksLeft > 0) {
    if (t < openMs + 90) return 0.f;
    life.blinksLeft--;
    life.blinkT0 = now;
    return 0.f;
  }
  life.blinking = false;
  return 0.f;
}

void setExpr(Expr e, uint32_t now, uint32_t forMs, Expr after = EX_NONE, uint32_t afterMs = 0) {
  life.expr = e;
  life.exprUntil = forMs ? now + forMs : 0;
  life.after = after;
  life.afterMs = afterMs;
  Serial.printf("expression: %s\n", kExprName[e]);
}

void lookAt(float x, float y, uint32_t now, uint32_t holdMs) {
  life.tx = x;
  life.ty = y;
  life.gazeBackAt = holdMs ? now + holdMs : 0;
}

void updateLife(uint32_t now) {
  float dt = (float)(now - life.lastMs);
  life.lastMs = now;
  if (life.exprUntil && (int32_t)(now - life.exprUntil) >= 0) {
    if (life.after != EX_NONE) {
      Expr a = life.after;
      setExpr(a, now, life.afterMs);
    } else {
      setExpr(EX_NORMAL, now, 0);
    }
  }
  if (life.gazeBackAt && (int32_t)(now - life.gazeBackAt) >= 0) {
    life.tx = life.ty = 0;
    life.gazeBackAt = 0;
  }
  if (life.idle && !life.sleeping) {
    if (!life.blinking && (int32_t)(now - life.nextBlink) >= 0) {
      startBlink(now, -1, 60, random(100) < 20 ? 1 : 0);
      life.nextBlink = now + random(2500, 6500);
    }
    if ((int32_t)(now - life.nextGlance) >= 0) {
      static const int8_t kSpots[][2] = {{-14, 0}, {14, 0}, {-12, -7}, {12, -7}, {0, 7}, {-10, 5}, {10, 5}};
      int k = random(sizeof(kSpots) / sizeof(kSpots[0]));
      uint32_t hold = random(800, 2200);
      lookAt(kSpots[k][0], kSpots[k][1], now, hold);
      life.nextGlance = now + hold + random(3000, 8000);
      if (life.expr == EX_NORMAL && random(100) < 8) setExpr(EX_HAPPY, now, 1800);
    }
  }
  (void)dt;
  life.gx = life.tx;  // eyes jump to where they look (like real eyes), one quick redraw
  life.gy = life.ty;
}

FaceModel modelNow(uint32_t now) {
  FaceModel m = kOpenFace;
  uint8_t exprLid = 0;
  if (life.sleeping) {
    m.mouth = MOUTH_SMALL;
  } else {
    switch (life.expr) {
      case EX_HAPPY: m.eyes = EYE_HAPPY; m.mouth = MOUTH_BIG; break;
      case EX_SURPRISED: m.big = 1; m.mouth = MOUTH_O; break;
      case EX_SAD: m.mouth = MOUTH_FROWN; exprLid = 16; m.gy = 6; break;
      default: break;
    }
  }
  m.gx += (int8_t)lroundf(life.gx);
  m.gy += (int8_t)lroundf(life.gy);
  float closed = life.sleeping ? 1.f : blinkClosed(now);
  uint8_t full = closedLid(m);
  for (int side = 0; side < 2; side++) {
    uint8_t lid = exprLid;
    if (life.sleeping || life.blinkEye < 0 || life.blinkEye == side) {
      uint8_t b = (uint8_t)lroundf(closed * full);
      if (b > lid) lid = b;
    }
    m.lid[side] = lid;
  }
  if (!life.sleeping && life.blinking && life.blinkEye >= 0 && m.eyes == EYE_ROUND) m.mouth = MOUTH_BIG;  // wink
  return m;
}

// ---------------- input: Serial Monitor and the BOOT button ----------------

void printHelp() {
  Serial.println("Commands (type, then Enter):");
  Serial.println("  b blink   w wink   h happy   s surprised   d sad   z sleep/wake   n normal");
  Serial.println("  4 left   6 right   8 up   2 down   5 ahead   m idle on/off   f repaint   x restart   ? help");
  Serial.println("  speed 2   restart the screen at 2 MHz (1..40)    drive 0   signal pin strength 0..3");
  Serial.println("BOOT button: poke");
}

void wake() {
  if (life.sleeping) {
    life.sleeping = false;
    Serial.println("awake");
  }
}

void handleCommand(const String& line, uint32_t now) {
  String s = line;
  s.trim();
  if (s.length() == 0) return;
  if (s.startsWith("speed")) {
    int mhz = s.substring(5).toInt();
    if (mhz < 1 || mhz > 40) {
      Serial.println("speed must be 1..40 (MHz), e.g.  speed 2");
      return;
    }
    gSpeedMHz = mhz;
    Serial.printf("speed %d MHz: restarting the screen and painting the face\n", mhz);
    restartScreen();
    paintFaceOnBackground(modelNow(now));
    return;
  }
  if (s.startsWith("drive")) {
    String arg = s.substring(5);
    arg.trim();
    int level = arg.toInt();
    if (arg.length() != 1 || level < 0 || level > 3) {
      Serial.println("drive must be 0..3, e.g.  drive 0");
      return;
    }
    gDrive = level;
    Serial.printf("drive %d: restarting the screen and painting the face\n", level);
    restartScreen();
    paintFaceOnBackground(modelNow(now));
    return;
  }
  for (unsigned i = 0; i < s.length(); i++) {
    switch (s[i]) {
      case 'b': wake(); startBlink(now, -1, 60, 0); break;
      case 'w': wake(); startBlink(now, 1, 260, 0); break;
      case 'h': wake(); setExpr(EX_HAPPY, now, 3000); break;
      case 's': wake(); setExpr(EX_SURPRISED, now, 2500); break;
      case 'd': wake(); setExpr(EX_SAD, now, 3000); break;
      case 'n': wake(); setExpr(EX_NORMAL, now, 0); lookAt(0, 0, now, 0); break;
      case 'z':
        life.sleeping = !life.sleeping;
        Serial.println(life.sleeping ? "sleeping (z again, any command or the BOOT button wakes it)" : "awake");
        break;
      case '4': wake(); lookAt(-14, 0, now, 3000); break;
      case '6': wake(); lookAt(14, 0, now, 3000); break;
      case '8': wake(); lookAt(0, -8, now, 3000); break;
      case '2': wake(); lookAt(0, 8, now, 3000); break;
      case '5': lookAt(0, 0, now, 0); break;
      case 'm':
        life.idle = !life.idle;
        Serial.printf("idle animation %s\n", life.idle ? "on" : "off");
        break;
      case 'f': {
        uint32_t t0 = millis();
        paintFull(gShown, {0, 0, kW, kH});
        Serial.printf("whole face repainted in %lu ms\n", (unsigned long)(millis() - t0));
        break;
      }
      case 'x':
        restartScreen();
        paintFaceOnBackground(modelNow(now));
        break;
      case '?': printHelp(); break;
      default: break;
    }
  }
}

void pollSerial(uint32_t now) {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      handleCommand(line, now);
      line = "";
    } else if (line.length() < 32) {
      line += c;
    }
  }
}

void pollPoke(uint32_t now) {
  if (POKE_PIN < 0) return;
  static bool wasDown = false;
  static uint32_t changedAt = 0;
  bool down = digitalRead(POKE_PIN) == LOW;
  if (down != wasDown && now - changedAt > 40) {
    wasDown = down;
    changedAt = now;
    if (down) {
      Serial.println("poke!");
      wake();
      setExpr(EX_SURPRISED, now, 800, EX_HAPPY, 2000);
    }
  }
}

// ---------------- setup / loop ----------------

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  if (SD_CS_PIN >= 0) {
    pinMode(SD_CS_PIN, OUTPUT);
    digitalWrite(SD_CS_PIN, HIGH);
  }
  if (POKE_PIN >= 0) pinMode(POKE_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face flat 1.5 - ILI9488, %d MHz, rotation %d, flat colours, changed pixels only\n", ANIM_MHZ,
                ROTATION);
  randomSeed(esp_random());
  for (int i = 0; i < P_COUNT; i++) gColour[i] = tft.color888(kPalette[i][0], kPalette[i][1], kPalette[i][2]);

  restartScreen();  // the screen clears to mint (~4 s at 1 MHz)
  uint32_t now = millis();
  life.lastMs = now;
  life.nextBlink = now + 1500;
  life.nextGlance = now + 4000;
  paintFaceOnBackground(modelNow(now));
  printHelp();
}

void loop() {
  uint32_t now = millis();
  pollSerial(now);
  pollPoke(now);
  updateLife(now);
  showModel(modelNow(now));
  if (HEAL) {
    healStep(now);
    reassertSettings(now);
  }
  static uint32_t lastRestart = millis();
  if (AUTO_RESTART_MS && now - lastRestart >= AUTO_RESTART_MS && !life.blinking) {
    autoRestart(modelNow(now));
    lastRestart = millis();
  }
  delay(2);
}
