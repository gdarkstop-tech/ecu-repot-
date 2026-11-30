// Controller check screen for the 3.5" colour screen (480 x 320): a drawn Xbox controller whose
// buttons, sticks and triggers light up as they are used, plus link quality, the SIMULATED wheel
// outputs, the motor-safety state and the distance sensor. Same information as the OLED version
// (pad_screen.h), drawn in high quality.
#pragma once
#include "drive.h"
#include "gamepad.h"
#include "ui_theme.h"

namespace ui {

struct PadView {
  int view = 1;  // player shown (1 or 2)
  bool connected[2] = {false, false};
  int8_t battery[2] = {-1, -1};  // percent, -1 unknown
  int16_t rssi[2] = {0, 0};      // dBm
  robot::GamepadState state;
  uint16_t rate = 0;     // reports per second
  uint16_t maxGapMs = 0;
  bool pairing = false;
  uint16_t pairingLeftS = 0;
  const char* safety = "locked";  // MotorSafety state, shown as is
  robot::WheelCmd wheels;         // simulated outputs (-1..1)
  bool forwardBlocked = false;
  const char* range = "fault";    // distance monitor state: clear / near / stop / stale / fault
  int rangeMm = -1;               // -1 unknown, 0xFFFF nothing in range
};

void drawPadScreen(Canvas& c, const PadView& v);

}  // namespace ui
