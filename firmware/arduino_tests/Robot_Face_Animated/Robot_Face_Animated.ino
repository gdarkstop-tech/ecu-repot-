// Robot face - animated 1.2 (LovyanGFX + ILI9488). Blinks, looks around, changes expression,
// and reacts to the Serial Monitor and to the BOOT button on the ESP32 board.
// ESP32-S3 N16R8, Arduino IDE, LovyanGFX 1.3.1 (Library Manager: "LovyanGFX").
//
// Built on Robot face 6.0, which drew the full face on 2026-12-12. Same screen settings:
//   ILI9488, SPI2, mode 0, DMA off, rotation 3, 150 ms wait after RESET + a second wake-up,
//   pins SCK 12, MOSI 11, DC 2, CS 47, RESET 1.
// Animation: only the parts that change are redrawn (an eye, or the mouth).
// 1.0 animated at 10 MHz: the screen showed only a thin green line at the top (the first strip),
// then took nothing more. So 1.1:
//   * animates at 1 MHz by default (proven). At 1 MHz a blink frame takes ~0.3 s, so blinks
//     look jerky. Find the fastest clean speed with  speed 2 ,  speed 4 , ... (see below);
//   * drives the screen pins with gentler edges (PIN_DRIVE 0): slower edges ring less on long
//     jumper wires, the most likely reason fast speeds fail. Software only, no wiring change;
//   * restarts the screen before every speed / drive change, so a failed speed cannot leave it
//     stuck, and makes LovyanGFX re-send the drawing window after every restart (1.0 bug).
//   * GPIO10 (microSD card chip select, shares MOSI/SCK with the screen) is held HIGH so a
//     connected card ignores the screen traffic.
// 1.1 photos: the face drew, then some eye updates arrived scrambled - an eye box full of stripes
// (pixel data corrupted on the wires) and slanted copies of eyes (a corrupted drawing-window
// command, repeated because LovyanGFX skips re-sending a window it thinks is unchanged).
// So 1.2 adds self-healing (HEAL 1) and goes back to the ESP32's default pin strength (drive 2,
// as in every run that drew the face cleanly):
//   * the drawing window is re-sent before every block, so one bad command cannot repeat;
//   * a thin band of the face is redrawn every 250 ms, top to bottom, so any damage is repaired
//     within ~20 s (the band has the same content, so a clean screen does not change);
//   * every 5 s the screen's settings (orientation, colour format, normal mode, display on) are
//     sent again, in case a corrupted byte changed one of them.
// This hides the damage; the cause (bits lost on the wires) is still there.
//
// Serial Monitor (115200, "Newline" or "Both NL & CR"), type a letter then Enter:
//   b blink   w wink   h happy   s surprised   d sad   z sleep / wake   n normal
//   4 look left   6 look right   8 look up   2 look down   5 look ahead
//   m idle animation on/off   f redraw the whole face   x restart the screen   ?  this help
//   speed 4    restart the screen and redraw at 4 MHz (1..40). Try 2, 4, 6, 8 ... and keep the
//              fastest speed where the face redraws cleanly; if it breaks, go back one step.
//   drive 0    edge strength of the screen pins: 0 gentlest .. 3 strongest (2 = ESP32 default)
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
#define ANIM_MHZ 1         // animation speed (1 = proven); try faster ones with "speed N"
#define ROTATION 3         // 3 = upright on this screen
#define SWAP_RB 0          // 1 = red and blue swapped
#define START_WAIT_MS 150  // datasheet minimum before Sleep Out is 120 ms after RESET
#define POKE_PIN 0         // BOOT button on the ESP32 board (pressed = LOW); -1 = off
#define SD_CS_PIN 10       // microSD chip select, held HIGH; -1 = leave alone
#define PIN_DRIVE 2        // screen pin edge strength: 0 gentlest .. 3 strongest (2 = ESP32 default)
#define HEAL 1             // 1 = self-healing on (see the top of this file)
#define HEAL_BAND_ROWS 4   // rows redrawn per healing step
#define HEAL_EVERY_MS 250  // one healing step this often (whole screen every ~20 s)
#define REASSERT_EVERY_MS 5000  // screen settings sent again this often

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

// ---------------- screen (same as Robot face 6.0) ----------------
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

  Panel_ILI9488_Timed* timedPanel() { return &_panel; }

  // New SPI speed for the next transfers (call outside startWrite/endWrite).
  void setSpeedMHz(int mhz) {
    auto b = _bus.config();
    b.freq_write = (uint32_t)mhz * 1000000u;
    b.freq_read = (uint32_t)mhz * 1000000u;
    _bus.config(b);  // LovyanGFX recomputes the clock divider at the next transfer
  }
};

LGFX tft;

// ===== face renderer (plain C++, no Arduino calls) =====
// Every shape is a signed distance field, so all edges are anti-aliased. The renderer can draw
// any rectangle of the screen, so only the parts that change need to be sent.

const int kW = 480, kH = 320;

struct Rgb {
  float r, g, b;
};

const Rgb kBgTop = {152, 234, 198};     // mint green at the top
const Rgb kBgBottom = {92, 204, 158};   // deeper green at the bottom
const Rgb kInk = {22, 32, 40};          // eyes and mouth
const Rgb kShine = {255, 255, 255};     // eye highlights
const Rgb kCheek = {255, 118, 146};     // cheeks
const Rgb kTongue = {236, 104, 128};    // inside of the "O" mouth

const float kEyeDX = 92, kEyeY = 128, kEyeHalfW = 32, kEyeHalfH = 48;
const float kCheekDX = 150, kCheekY = 204, kCheekRX = 34, kCheekRY = 18, kCheekAlpha = 0.72f;
const float kHappyArcR = 30, kHappyArcHalfAngle = 1.05f, kHappyArcThick = 13, kHappyArcDrop = 14;

enum EyeStyle : uint8_t { EYE_ROUND = 0, EYE_HAPPY = 1 };
enum MouthStyle : uint8_t { MOUTH_SMILE = 0, MOUTH_BIG, MOUTH_SMALL, MOUTH_O, MOUTH_FROWN };

struct Face {
  float open[2];        // eye openness 0 (closed) .. 1 (open); [0] = left eye as you look at it
  float lookX, lookY;   // where the eyes look, in pixels
  float scale;          // eye size, 1 = normal
  EyeStyle eyes;
  MouthStyle mouth;
};
const Face kNeutralFace = {{1.f, 1.f}, 0.f, 0.f, 1.f, EYE_ROUND, MOUTH_SMILE};

struct Box {
  int x0, y0, x1, y1;  // x1, y1 exclusive
};

// (All types come before the first function: the Arduino IDE puts function declarations there.)
struct ArcGeo {
  float cx, cy, R, ha, th;
  bool above;  // true = arc above the centre (a frown, or a happy closed eye)
};

struct EyeGeo {
  float cx, cy, hw, hh, r, shine;  // round eye
  ArcGeo arc;                      // happy eye
};

struct FaceGeo {
  Face f;
  EyeGeo eye[2];
  Box eyeBox[2];
  ArcGeo mouthArc;
  Box mouthBox;
};

static inline Box unite(const Box& a, const Box& b) {
  return {a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1,
          a.y1 > b.y1 ? a.y1 : b.y1};
}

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

// Thick arc below (cx, cy), opening upwards, with round ends. Mirror y around cy for an arc above.
static float sdSmile(float px, float py, float cx, float cy, float R, float halfAngle, float thick) {
  float vx = px - cx, vy = py - cy, len = sqrtf(vx * vx + vy * vy);
  float s = sinf(halfAngle), c = cosf(halfAngle);
  if (vy > 0 && vy >= len * c) return fabsf(len - R) - thick * 0.5f;  // inside the arc's angle
  float ex = fabsf(vx) - R * s, ey = vy - R * c;                     // nearest round end
  return sqrtf(ex * ex + ey * ey) - thick * 0.5f;
}

static Box arcBox(const ArcGeo& a) {
  float half = a.R * sinf(a.ha) + a.th * 0.5f + 2.f;
  float nearY = a.R * cosf(a.ha) - a.th * 0.5f - 2.f, farY = a.R + a.th * 0.5f + 2.f;
  if (a.above) {
    return {(int)floorf(a.cx - half), (int)floorf(a.cy - farY), (int)ceilf(a.cx + half), (int)ceilf(a.cy - nearY)};
  }
  return {(int)floorf(a.cx - half), (int)floorf(a.cy + nearY), (int)ceilf(a.cx + half), (int)ceilf(a.cy + farY)};
}

static const float kMouthOCX = kW * 0.5f, kMouthOCY = 224, kMouthORX = 18, kMouthORY = 22;

FaceGeo makeGeo(const Face& f) {
  FaceGeo g;
  g.f = f;
  for (int side = 0; side < 2; side++) {
    EyeGeo& e = g.eye[side];
    float cx = kW * 0.5f + (side ? kEyeDX : -kEyeDX) + f.lookX;
    float fullH = kEyeHalfH * f.scale;
    float o = clampf(f.open[side], 0.f, 1.f);
    e.hw = kEyeHalfW * f.scale;
    e.hh = fmaxf(5.f, fullH * o);
    e.r = fminf(e.hw, e.hh);
    e.cx = cx;
    e.cy = kEyeY + f.lookY + (fullH - e.hh) * 0.35f;  // the lid closes mostly from the top
    e.shine = clampf((o - 0.6f) / 0.3f, 0.f, 1.f);  // highlights fade out as the eye closes
    e.arc = {cx, kEyeY + f.lookY + kHappyArcDrop * f.scale, kHappyArcR * f.scale, kHappyArcHalfAngle,
             kHappyArcThick * f.scale, true};
    if (f.eyes == EYE_HAPPY) {
      g.eyeBox[side] = arcBox(e.arc);
    } else {
      g.eyeBox[side] = {(int)floorf(e.cx - e.hw - 2), (int)floorf(e.cy - e.hh - 2), (int)ceilf(e.cx + e.hw + 2),
                        (int)ceilf(e.cy + e.hh + 2)};
    }
  }
  const float mx = kW * 0.5f;
  switch (f.mouth) {
    case MOUTH_BIG: g.mouthArc = {mx, 170, 72, 1.15f, 16, false}; break;
    case MOUTH_SMALL: g.mouthArc = {mx, 196, 40, 0.70f, 12, false}; break;
    case MOUTH_FROWN: g.mouthArc = {mx, 262, 46, 0.85f, 13, true}; break;
    default: g.mouthArc = {mx, 176, 66, 0.96f, 14, false}; break;  // smile (also used for the box of O)
  }
  if (f.mouth == MOUTH_O) {
    g.mouthBox = {(int)floorf(kMouthOCX - kMouthORX - 2), (int)floorf(kMouthOCY - kMouthORY - 2),
                  (int)ceilf(kMouthOCX + kMouthORX + 2), (int)ceilf(kMouthOCY + kMouthORY + 2)};
  } else {
    g.mouthBox = arcBox(g.mouthArc);
  }
  return g;
}

static inline bool inBox(const Box& b, float x, float y) { return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1; }

static float arcDist(const ArcGeo& a, float x, float y) {
  return sdSmile(x, a.above ? 2.f * a.cy - y : y, a.cx, a.cy, a.R, a.ha, a.th);
}

Rgb facePixel(float x, float y, const FaceGeo& g) {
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
      if (fabsf(x - cx) < kCheekRX + 8)
        mix(c, kCheek, kCheekAlpha * softEdge(sdEllipse(x, y, cx, kCheekY, kCheekRX, kCheekRY), 8.f));
    }
  }
  // eyes
  for (int side = 0; side < 2; side++) {
    if (!inBox(g.eyeBox[side], x, y)) continue;
    const EyeGeo& e = g.eye[side];
    if (g.f.eyes == EYE_HAPPY) {
      mix(c, kInk, edge(arcDist(e.arc, x, y)));
      continue;
    }
    float cover = edge(sdRoundRect(x, y, e.cx, e.cy, e.hw, e.hh, e.r));
    mix(c, kInk, cover);
    if (e.shine > 0.f && cover > 0.f) {  // highlights stay inside the eye
      float s = g.f.scale;
      mix(c, kShine, e.shine * cover * edge(sdCircle(x, y, e.cx + 11 * s, e.cy - e.hh * 0.5f, 12 * s)));
      mix(c, kShine, 0.9f * e.shine * cover * edge(sdCircle(x, y, e.cx - 12 * s, e.cy + e.hh * 0.46f, 6 * s)));
    }
  }
  // mouth
  if (inBox(g.mouthBox, x, y)) {
    if (g.f.mouth == MOUTH_O) {
      float inside = edge(sdEllipse(x, y, kMouthOCX, kMouthOCY, kMouthORX, kMouthORY));
      mix(c, kInk, inside);
      mix(c, kTongue, inside * edge(sdEllipse(x, y, kMouthOCX, kMouthOCY + 11, 11, 7)));
    } else {
      mix(c, kInk, edge(arcDist(g.mouthArc, x, y)));
    }
  }
  return c;
}
// ===== end of face renderer =====

// ---------------- drawing: only the rectangles that change ----------------

static const int kStripPixels = kW * 10;
static lgfx::rgb888_t gStrip[kStripPixels];

void drawRegion(const FaceGeo& g, Box b) {
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > kW) b.x1 = kW;
  if (b.y1 > kH) b.y1 = kH;
  int w = b.x1 - b.x0, h = b.y1 - b.y0;
  if (w <= 0 || h <= 0) return;
  int rowsPer = kStripPixels / w;
  if (rowsPer > h) rowsPer = h;
  for (int y = b.y0; y < b.y1; y += rowsPer) {
    int rows = (b.y1 - y) < rowsPer ? (b.y1 - y) : rowsPer;
    for (int r = 0; r < rows; r++) {
      for (int i = 0; i < w; i++) {
        Rgb c = facePixel(b.x0 + i + 0.5f, y + r + 0.5f, g);
        uint8_t R = (uint8_t)clampf(c.r + 0.5f, 0.f, 255.f), G = (uint8_t)clampf(c.g + 0.5f, 0.f, 255.f),
                B = (uint8_t)clampf(c.b + 0.5f, 0.f, 255.f);
        gStrip[r * w + i] = SWAP_RB ? lgfx::rgb888_t(B, G, R) : lgfx::rgb888_t(R, G, B);
      }
    }
    tft.timedPanel()->forgetWindow();  // always send the drawing window: a bad one cannot repeat
    tft.pushImage(b.x0, y, w, rows, gStrip);
  }
}

FaceGeo gDrawn;  // what is on the screen now
int gSpeedMHz = ANIM_MHZ;
int gDrive = PIN_DRIVE;

void drawWholeFace(const Face& f) {
  uint32_t t0 = millis();
  gDrawn = makeGeo(f);
  drawRegion(gDrawn, {0, 0, kW, kH});
  Serial.printf("whole face drawn in %lu ms at %d MHz\n", (unsigned long)(millis() - t0), gSpeedMHz);
}

static inline bool nearlyEq(float a, float b) { return fabsf(a - b) < 0.001f; }

bool eyeSame(const Face& a, const Face& b, int side) {
  return a.eyes == b.eyes && nearlyEq(a.scale, b.scale) && nearlyEq(a.lookX, b.lookX) &&
         nearlyEq(a.lookY, b.lookY) && nearlyEq(a.open[side], b.open[side]);
}

// Redraws only what differs between the face on the screen and the new one.
void showFace(const Face& f) {
  FaceGeo next = makeGeo(f);
  for (int side = 0; side < 2; side++) {
    if (!eyeSame(f, gDrawn.f, side)) drawRegion(next, unite(gDrawn.eyeBox[side], next.eyeBox[side]));
  }
  if (f.mouth != gDrawn.f.mouth) drawRegion(next, unite(gDrawn.mouthBox, next.mouthBox));
  gDrawn = next;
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
  bool idle = true;  // idle animation on/off
  // blink
  bool blinking = false;
  uint32_t blinkT0 = 0;
  int8_t blinkEye = -1;  // -1 both eyes, 0 / 1 = wink
  uint16_t closedMs = 60;
  uint8_t blinksLeft = 0;
  uint32_t nextBlink = 0;
  // gaze
  float gx = 0, gy = 0, tx = 0, ty = 0;
  uint32_t gazeBackAt = 0, nextGlance = 0;
  uint32_t lastMs = 0;
} life;

static float ease(float t) { t = clampf(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

void startBlink(uint32_t now, int8_t eye, uint16_t closedMs, uint8_t extra) {
  life.blinking = true;
  life.blinkT0 = now;
  life.blinkEye = eye;
  life.closedMs = closedMs;
  life.blinksLeft = extra;
}

// Eye openness factor of the running blink (1 = no blink).
float blinkOpen(uint32_t now) {
  if (!life.blinking) return 1.f;
  const float closeMs = 80, openMs = 110;
  float t = (float)(now - life.blinkT0);
  if (t < closeMs) return 1.f - ease(t / closeMs);
  t -= closeMs;
  if (t < life.closedMs) return 0.f;
  t -= life.closedMs;
  if (t < openMs) return ease(t / openMs);
  if (life.blinksLeft > 0) {  // double blink: start the next one after a short gap
    if (t < openMs + 90) return 1.f;
    life.blinksLeft--;
    life.blinkT0 = now;
    return 1.f;
  }
  life.blinking = false;
  return 1.f;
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

  // timed expressions
  if (life.exprUntil && (int32_t)(now - life.exprUntil) >= 0) {
    if (life.after != EX_NONE) {
      Expr a = life.after;
      setExpr(a, now, life.afterMs);
    } else {
      setExpr(EX_NORMAL, now, 0);
    }
  }
  // gaze back to the centre after a glance
  if (life.gazeBackAt && (int32_t)(now - life.gazeBackAt) >= 0) {
    life.tx = life.ty = 0;
    life.gazeBackAt = 0;
  }
  // idle life: blinks, glances, a rare smile
  if (life.idle && !life.sleeping) {
    if (!life.blinking && (int32_t)(now - life.nextBlink) >= 0) {
      startBlink(now, -1, 60, random(100) < 20 ? 1 : 0);
      life.nextBlink = now + random(2200, 6000);
    }
    if ((int32_t)(now - life.nextGlance) >= 0) {
      static const int8_t kSpots[][2] = {{-14, 0}, {14, 0}, {-12, -7}, {12, -7}, {0, 7}, {-10, 5}, {10, 5}};
      int k = random(sizeof(kSpots) / sizeof(kSpots[0]));
      uint32_t hold = random(700, 2000);
      lookAt(kSpots[k][0], kSpots[k][1], now, hold);
      life.nextGlance = now + hold + random(2500, 7000);
      if (life.expr == EX_NORMAL && random(100) < 8) setExpr(EX_HAPPY, now, 1500);
    }
  }
  // eyes move smoothly towards where they look
  float k = clampf(dt / 90.f, 0.f, 1.f);
  life.gx += (life.tx - life.gx) * k;
  life.gy += (life.ty - life.gy) * k;
  if (fabsf(life.tx - life.gx) < 0.5f) life.gx = life.tx;
  if (fabsf(life.ty - life.gy) < 0.5f) life.gy = life.ty;
}

Face faceNow(uint32_t now) {
  Face f = kNeutralFace;
  if (life.sleeping) {
    f.open[0] = f.open[1] = 0.f;
    f.mouth = MOUTH_SMALL;
  } else {
    switch (life.expr) {
      case EX_HAPPY: f.eyes = EYE_HAPPY; f.mouth = MOUTH_BIG; break;
      case EX_SURPRISED: f.scale = 1.15f; f.mouth = MOUTH_O; break;
      case EX_SAD: f.open[0] = f.open[1] = 0.85f; f.mouth = MOUTH_FROWN; f.lookY = 6; break;
      default: break;
    }
    float b = blinkOpen(now);
    for (int side = 0; side < 2; side++) {
      if (life.blinkEye < 0 || life.blinkEye == side) f.open[side] *= b;
    }
    if (life.blinking && life.blinkEye >= 0 && f.eyes == EYE_ROUND) f.mouth = MOUTH_BIG;  // wink
  }
  f.lookX += roundf(life.gx);
  f.lookY += roundf(life.gy);
  // round small steps so the screen is only redrawn for visible changes
  for (int side = 0; side < 2; side++) f.open[side] = roundf(f.open[side] * 16.f) / 16.f;
  return f;
}

// ---------------- self-healing ----------------

// Redraws one thin band of the face per call, top to bottom, with what should be on the screen.
void healStep(uint32_t now) {
  static uint32_t last = 0;
  static int band = 0;
  if (now - last < HEAL_EVERY_MS) return;
  last = now;
  int y0 = band * HEAL_BAND_ROWS;
  drawRegion(gDrawn, {0, y0, kW, y0 + HEAL_BAND_ROWS});
  band = (band + 1) % (kH / HEAL_BAND_ROWS);
}

// Sends the screen's settings again, in case a corrupted byte changed one of them.
void reassertSettings(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < REASSERT_EVERY_MS) return;
  last = now;
  tft.setRotation(ROTATION);  // orientation (MADCTL) and colour format (COLMOD)
  tft.startWrite();
  tft.writeCommand(0x13);  // normal display mode on
  tft.writeCommand(0x38);  // idle mode off
  tft.writeCommand(0x20);  // inversion off
  tft.writeCommand(0x29);  // display on
  tft.endWrite();
  tft.timedPanel()->forgetWindow();
}

// ---------------- input: Serial Monitor and the BOOT button ----------------

void printHelp() {
  Serial.println("Commands (type, then Enter):");
  Serial.println("  b blink   w wink   h happy   s surprised   d sad   z sleep/wake   n normal");
  Serial.println("  4 left   6 right   8 up   2 down   5 ahead   m idle on/off   f redraw   x restart   ? help");
  Serial.println("  speed 4   restart + redraw at 4 MHz (1..40)    drive 0   pin edge strength 0..3");
  Serial.println("BOOT button: poke");
}

// Edge strength of the screen's signal pins (SCK, MOSI, DC, CS).
void applyDrive(int level) {
  static const gpio_drive_cap_t kCaps[] = {GPIO_DRIVE_CAP_0, GPIO_DRIVE_CAP_1, GPIO_DRIVE_CAP_2, GPIO_DRIVE_CAP_3};
  const gpio_num_t pins[] = {GPIO_NUM_12, GPIO_NUM_11, GPIO_NUM_2, GPIO_NUM_47};
  for (gpio_num_t p : pins) gpio_set_drive_capability(p, kCaps[level & 3]);
}

// Restarts the screen at INIT_MHZ, then returns to the animation speed.
// fullClear = true: LovyanGFX init (RESET + start-up + clear to black, ~4 s at 1 MHz).
// fullClear = false: RESET pulse + start-up without clearing (~0.6 s); the face is redrawn after.
void restartScreen(bool fullClear) {
  tft.setSpeedMHz(INIT_MHZ);
  tft.timedPanel()->forgetWindow();
  uint32_t t0 = millis();
  bool ok;
  if (fullClear) {
    ok = tft.init();
  } else {
    pinMode(1, OUTPUT);
    digitalWrite(1, LOW);  // RESET
    delay(20);
    digitalWrite(1, HIGH);
    delay(150);                         // datasheet: no Sleep Out within 120 ms of RESET
    ok = tft.init_without_reset(false);  // start-up list (waits 150 ms again), no clear
  }
  tft.setRotation(ROTATION);
  tft.timedPanel()->forgetWindow();
  tft.setSpeedMHz(gSpeedMHz);
  tft.startWrite();  // first transfer at the new speed: LovyanGFX sets its pins up again here
  tft.endWrite();
  applyDrive(gDrive);  // so the edge strength is applied after that
  Serial.printf("screen restart %s in %lu ms (now %d MHz, drive %d)\n", ok ? "ok" : "FAILED",
                (unsigned long)(millis() - t0), gSpeedMHz, gDrive);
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
      Serial.println("speed must be 1..40 (MHz), e.g.  speed 4");
      return;
    }
    gSpeedMHz = mhz;
    Serial.printf("speed %d MHz: restarting the screen, then redrawing the whole face\n", mhz);
    restartScreen(false);
    drawWholeFace(faceNow(now));
    Serial.println("  clean face? try the next speed up.  broken / black / lines? go back one step.");
    return;
  }
  if (s.startsWith("drive")) {
    int level = s.substring(5).toInt();
    if (level < 0 || level > 3 || s.substring(5).length() == 0) {
      Serial.println("drive must be 0..3, e.g.  drive 0");
      return;
    }
    gDrive = level;
    Serial.printf("drive %d: restarting the screen, then redrawing the whole face\n", level);
    restartScreen(false);
    drawWholeFace(faceNow(now));
    return;
  }
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case 'b': wake(); startBlink(now, -1, 60, 0); break;
      case 'w': wake(); startBlink(now, 1, 260, 0); break;  // one eye closes, big smile (see faceNow)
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
      case 'x':
        restartScreen(true);
        drawWholeFace(faceNow(now));
        break;
      case 'f': drawWholeFace(gDrawn.f); break;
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
  if (down != wasDown && now - changedAt > 40) {  // simple debounce
    wasDown = down;
    changedAt = now;
    if (down) {
      Serial.println("poke!");
      wake();
      startBlink(now, -1, 40, 0);
      setExpr(EX_SURPRISED, now, 700, EX_HAPPY, 1800);
    }
  }
}

// ---------------- setup / loop ----------------

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  if (SD_CS_PIN >= 0) {  // keep a connected microSD card deselected
    pinMode(SD_CS_PIN, OUTPUT);
    digitalWrite(SD_CS_PIN, HIGH);
  }
  if (POKE_PIN >= 0) pinMode(POKE_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.printf("Robot face animated 1.2 - ILI9488, start-up %d MHz, animation %d MHz, drive %d, rotation %d\n",
                INIT_MHZ, ANIM_MHZ, PIN_DRIVE, ROTATION);
  randomSeed(esp_random());

  restartScreen(true);  // starts at INIT_MHZ, then switches to ANIM_MHZ
  uint32_t now = millis();
  life.lastMs = now;
  life.nextBlink = now + 1500;
  life.nextGlance = now + 3500;
  drawWholeFace(faceNow(now));

  // how fast is one eye at this speed?
  uint32_t t0 = millis();
  drawRegion(gDrawn, gDrawn.eyeBox[0]);
  Serial.printf("one eye redraw: %lu ms\n", (unsigned long)(millis() - t0));
  printHelp();
  Serial.println("To make it smoother, type  speed 2  then  speed 4 ,  speed 6 ,  speed 8 ... one at a time.");
  Serial.println("Keep the fastest speed where the whole face redraws cleanly. If one breaks, go back a step.");
}

void loop() {
  uint32_t now = millis();
  pollSerial(now);
  pollPoke(now);
  updateLife(now);
  Face f = faceNow(now);
  showFace(f);
  if (HEAL) {
    healStep(now);
    reassertSettings(now);
  }
  delay(4);
}
