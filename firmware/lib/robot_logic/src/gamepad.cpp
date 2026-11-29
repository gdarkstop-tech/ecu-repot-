#include "gamepad.h"

#include <math.h>

namespace robot {
namespace {

const char* const kButtonNames[kPadButtonCount] = {"A",    "B",     "X",    "Y",     "LB",    "RB",
                                                   "LS",   "RS",    "Menu", "View",  "Xbox",  "Share",
                                                   "Up",   "Down",  "Left", "Right", "LT",    "RT"};
const char* const kModes[] = {"companion", "menu", "driving", "game", "diagnostic"};
const char* const kActions[] = {"none",    "select",  "back",     "estop",     "mute_toggle",
                                "camera",  "prev_face", "next_face", "nav_up",  "nav_down",
                                "nav_left", "nav_right", "main_menu", "mode_select"};
static_assert(sizeof(kModes) / sizeof(*kModes) == (size_t)OpMode::kCount, "modes");
static_assert(sizeof(kActions) / sizeof(*kActions) == (size_t)PadAction::kCount, "actions");

constexpr float kTriggerOn = 0.5f, kTriggerOff = 0.35f;

inline float clean(float v, float lo, float hi) {
  if (!isfinite(v)) return 0;
  return v < lo ? lo : (v > hi ? hi : v);
}

int bitIndex(uint32_t bit) {
  for (int i = 0; i < kPadButtonCount; i++)
    if (bit == (1u << i)) return i;
  return -1;
}

}  // namespace

const char* padButtonName(uint32_t bit) {
  int i = bitIndex(bit);
  return i < 0 ? "?" : kButtonNames[i];
}
const char* toString(OpMode m) { return (size_t)m < (size_t)OpMode::kCount ? kModes[(size_t)m] : "?"; }
const char* toString(PadAction a) { return (size_t)a < (size_t)PadAction::kCount ? kActions[(size_t)a] : "?"; }

float normAxis(int32_t raw, int32_t lo, int32_t hi) {
  if (hi <= lo) return 0;
  float mid = (lo + hi) / 2.0f, half = (hi - lo) / 2.0f;
  return clean((raw - mid) / half, -1, 1);
}

float normTrigger(int32_t raw, int32_t hi) { return hi <= 0 ? 0 : clean((float)raw / hi, 0, 1); }

float axisDeadzone(float v, float dz) {
  if (!isfinite(v)) return 0;
  float a = fabsf(v);
  if (a <= dz || dz >= 1) return 0;
  float s = fminf(1.0f, (a - dz) / (1.0f - dz));
  return v < 0 ? -s : s;
}

PadEdges PadTracker::update(GamepadState& s) {
  PadEdges e;
  if (!s.connected) {
    s = GamepadState();
    e.released = last_;
    last_ = 0;
    return e;
  }
  s.lx = clean(s.lx, -1, 1);
  s.ly = clean(s.ly, -1, 1);
  s.rx = clean(s.rx, -1, 1);
  s.ry = clean(s.ry, -1, 1);
  s.lt = clean(s.lt, 0, 1);
  s.rt = clean(s.rt, 0, 1);
  uint32_t b = s.buttons & ~(kPadLT | kPadRT);
  // Triggers count as buttons with hysteresis, so a trigger resting near half-way cannot chatter.
  if (s.lt >= kTriggerOn || ((last_ & kPadLT) && s.lt > kTriggerOff)) b |= kPadLT;
  if (s.rt >= kTriggerOn || ((last_ & kPadRT) && s.rt > kTriggerOff)) b |= kPadRT;
  s.buttons = b;
  e.pressed = b & ~last_;
  e.released = last_ & ~b;
  e.held = b;
  last_ = b;
  return e;
}

PadMapping::PadMapping() {
  for (auto& row : table_)
    for (auto& a : row) a = PadAction::None;
  for (int m = 0; m < (int)OpMode::kCount; m++) {
    OpMode mode = (OpMode)m;
    bind(mode, kPadA, PadAction::Select);
    bind(mode, kPadB, mode == OpMode::Driving ? PadAction::EStop : PadAction::Back);
    bind(mode, kPadX, PadAction::MuteToggle);
    bind(mode, kPadY, PadAction::Camera);
    bind(mode, kPadMenu, PadAction::MainMenu);
    bind(mode, kPadView, PadAction::ModeSelect);
    if (mode == OpMode::Companion || mode == OpMode::Driving) {
      bind(mode, kPadLB, PadAction::PrevFace);
      bind(mode, kPadRB, PadAction::NextFace);
    }
    bind(mode, kPadUp, PadAction::NavUp);
    bind(mode, kPadDown, PadAction::NavDown);
    bind(mode, kPadLeft, PadAction::NavLeft);
    bind(mode, kPadRight, PadAction::NavRight);
  }
}

void PadMapping::bind(OpMode m, uint32_t button, PadAction a) {
  int i = bitIndex(button);
  if (i >= 0 && (size_t)m < (size_t)OpMode::kCount) table_[(int)m][i] = a;
}

PadAction PadMapping::actionFor(OpMode m, uint32_t button) const {
  int i = bitIndex(button);
  return i < 0 || (size_t)m >= (size_t)OpMode::kCount ? PadAction::None : table_[(int)m][i];
}

int PadMapping::actions(OpMode m, uint32_t pressed, PadAction* out, int max) const {
  int n = 0;
  if ((size_t)m >= (size_t)OpMode::kCount) return 0;
  for (int pass = 0; pass < 2; pass++)  // pass 0: emergency stops only, pass 1: the rest
    for (int i = 0; i < kPadButtonCount && n < max; i++) {
      if (!(pressed & (1u << i))) continue;
      PadAction a = table_[(int)m][i];
      if (a == PadAction::None || (pass == 0) != (a == PadAction::EStop)) continue;
      out[n++] = a;
    }
  return n;
}

int PlayerSlots::connect(uint64_t id) {
  for (int i = 0; i < kMax; i++)
    if (used_[i] && id_[i] == id) {
      on_[i] = true;
      return i + 1;
    }
  for (int i = 0; i < kMax; i++)
    if (!used_[i]) {
      used_[i] = on_[i] = true;
      id_[i] = id;
      return i + 1;
    }
  return 0;
}

void PlayerSlots::disconnect(uint64_t id) {
  for (int i = 0; i < kMax; i++)
    if (used_[i] && id_[i] == id) on_[i] = false;
}

void PlayerSlots::release(int player) {
  if (player < 1 || player > kMax) return;
  used_[player - 1] = on_[player - 1] = false;
  id_[player - 1] = 0;
}

bool PlayerSlots::connected(int player) const { return player >= 1 && player <= kMax && on_[player - 1]; }

int PlayerSlots::playerOf(uint64_t id) const {
  for (int i = 0; i < kMax; i++)
    if (used_[i] && id_[i] == id) return i + 1;
  return 0;
}

int PlayerSlots::count() const { return (int)on_[0] + (int)on_[1]; }

}  // namespace robot
