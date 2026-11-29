// Game controllers, independent of the Bluetooth stack.
//
// A BLE driver (later phase: Xbox Wireless Controller model 1708 over BLE) fills a GamepadState
// per controller. Everything here — sanitising, button edges, dead zones, the per-mode mapping
// of buttons to actions, and which controller is player 1 — is portable and unit-tested.
//
// Player 1 has driving authority; player 2 joins games and secondary interactions but is never
// handed the motors automatically (not even when player 1 disconnects).
#pragma once
#include <stdint.h>

namespace robot {

enum PadButton : uint32_t {
  kPadA = 1u << 0,
  kPadB = 1u << 1,
  kPadX = 1u << 2,
  kPadY = 1u << 3,
  kPadLB = 1u << 4,
  kPadRB = 1u << 5,
  kPadLS = 1u << 6,  // left stick click
  kPadRS = 1u << 7,
  kPadMenu = 1u << 8,
  kPadView = 1u << 9,
  kPadXbox = 1u << 10,
  kPadShare = 1u << 11,
  kPadUp = 1u << 12,
  kPadDown = 1u << 13,
  kPadLeft = 1u << 14,
  kPadRight = 1u << 15,
  kPadLT = 1u << 16,  // derived from the analog trigger (with hysteresis)
  kPadRT = 1u << 17,
};
constexpr int kPadButtonCount = 18;
const char* padButtonName(uint32_t bit);

struct GamepadState {
  bool connected = false;
  float lx = 0, ly = 0, rx = 0, ry = 0;  // -1..1; +y = stick pushed away from the player
  float lt = 0, rt = 0;                  // 0..1
  uint32_t buttons = 0;                  // PadButton bits
};

// Raw report values -> normalised (helpers for the BLE driver).
float normAxis(int32_t raw, int32_t rawMin, int32_t rawMax);  // -> -1..1
float normTrigger(int32_t raw, int32_t rawMax);               // -> 0..1
float axisDeadzone(float v, float dz);                        // 0 inside, rescaled outside

struct PadEdges {
  uint32_t pressed = 0, released = 0, held = 0;
};

// Sanitises a report (non-finite -> 0, clamped), derives the LT/RT buttons and returns the
// button edges. A disconnect releases every button.
class PadTracker {
 public:
  PadEdges update(GamepadState& s);
  void reset() { last_ = 0; }

 private:
  uint32_t last_ = 0;
};

enum class OpMode : uint8_t { Companion, Menu, Driving, Game, Diagnostic, kCount };
enum class PadAction : uint8_t {
  None, Select, Back, EStop, MuteToggle, Camera, PrevFace, NextFace, NavUp, NavDown, NavLeft, NavRight,
  MainMenu, ModeSelect, kCount
};
const char* toString(OpMode m);
const char* toString(PadAction a);

// Button -> action, per operating mode, configurable at run time. Defaults follow the BMO
// controller plan: A select, B emergency stop while driving / back elsewhere, X mute,
// Y camera, LB/RB previous/next face, D-pad navigation, Menu = main menu, View = mode select.
class PadMapping {
 public:
  PadMapping();
  void bind(OpMode m, uint32_t button, PadAction a);
  PadAction actionFor(OpMode m, uint32_t button) const;
  // The actions triggered by this frame's presses; an emergency stop always comes first.
  int actions(OpMode m, uint32_t pressed, PadAction* out, int max) const;

 private:
  PadAction table_[(int)OpMode::kCount][kPadButtonCount];
};

// Up to two controllers. A controller keeps its player number when it reconnects; player 1 is
// the first one ever connected (until it is released explicitly).
class PlayerSlots {
 public:
  static constexpr int kMax = 2;
  int connect(uint64_t id);     // -> player 1 or 2, or 0 when both slots are taken
  void disconnect(uint64_t id); // keeps the slot reserved for a reconnect
  void release(int player);     // forget a controller (e.g. "pair a new controller")
  bool connected(int player) const;
  int playerOf(uint64_t id) const;
  int count() const;
  bool hasFreeSlot() const { return !used_[0] || !used_[1]; }

 private:
  uint64_t id_[kMax] = {0, 0};
  bool used_[kMax] = {false, false};
  bool on_[kMax] = {false, false};
};

}  // namespace robot
