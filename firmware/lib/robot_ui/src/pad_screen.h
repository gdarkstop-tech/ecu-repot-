// Controller diagnostic screen (SH1106 128x64): what one controller is sending right now, both
// controllers' link status, the pairing window, and the SIMULATED wheel outputs with the motor
// safety state and the distance sensor. Pure drawing on a u8g2_t, so the host simulator renders
// exactly what the OLED shows.
#pragma once
#include <stdint.h>

#include <clib/u8g2.h>

#include "drive.h"
#include "gamepad.h"

namespace robot {

struct PadScreenModel {
  int view = 1;                         // player whose controls are drawn
  bool connected[2] = {false, false};
  int8_t battery[2] = {-1, -1};         // percent, -1 unknown
  int16_t rssi[2] = {0, 0};
  GamepadState state;                   // the viewed player's input
  uint16_t rate = 0;                    // reports per second (viewed player)
  uint16_t maxGapMs = 0;
  bool pairing = false;
  uint16_t pairingLeftS = 0;
  bool scanning = false;
  const char* mode = "drive";
  const char* safety = "locked";        // MotorSafety state
  WheelCmd wheels;                      // simulated outputs
  bool forwardBlocked = false;
  const char* range = "fault";          // distance monitor state
  int rangeMm = -1;                     // -1 unknown, 0xFFFF = nothing in range
  const char* note = "";                // last event, shown when nothing is connected
};

void drawPadScreen(u8g2_t* g, const PadScreenModel& m);

}  // namespace robot
