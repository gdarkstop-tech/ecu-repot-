// Xbox Wireless Controller input over Bluetooth LE (HID over GATT), decoded into GamepadState.
//
// Model 1708 (Xbox One S, BLE firmware 5.x) and Series X|S controllers send the same main input
// report (Report ID 1, 16 bytes; some stacks prepend the report id -> 17 bytes):
//
//   bytes 0-1  left stick X   uint16 LE, 0..65535, centre 0x8000, 0 = left
//   bytes 2-3  left stick Y   uint16 LE, 0 = stick pushed UP
//   bytes 4-5  right stick X, 6-7 right stick Y (same encoding)
//   bytes 8-9  LT, 10-11 RT   10-bit, 0..1023
//   byte  12   D-pad hat: 0 centre, 1 up, 2 up-right, 3 right ... 8 up-left
//   byte  13   A b0, B b1, X b3, Y b4, LB b6, RB b7
//   byte  14   View b2, Menu b3, Xbox b4, LS b5, RS b6
//   byte  15   Share b0 (Series X|S) / "AC Back" (1708)
//
// The 1708 reports the Xbox button separately (Report ID 2, 1 byte, bit 0 = AC Home).
// Sources: asukiaaa/arduino-XboxControllerNotificationParser and lemmingdev/esp32-ble-gamepad
// (BleXInputDescriptors.h). The pad_diag firmware prints raw reports so the layout can be
// confirmed on the actual controller.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "gamepad.h"

namespace robot {

constexpr size_t kXboxMainReportLen = 16;

class XboxDecoder {
 public:
  // reportId: from the characteristic's Report Reference descriptor (0 = unknown: decided by
  // length). Returns true when `out` was updated.
  bool feed(uint8_t reportId, const uint8_t* data, size_t len, GamepadState& out);
  void reset() { home_ = false; haveMain_ = false; }
  uint32_t mainReports() const { return mainReports_; }
  uint32_t otherReports() const { return otherReports_; }

 private:
  GamepadState last_;
  bool haveMain_ = false;
  bool home_ = false;  // Xbox button from report 2 (1708)
  uint32_t mainReports_ = 0, otherReports_ = 0;
};

// Decodes one main report (16 bytes, or 17 starting with report id 0x01). False = not one.
bool parseXboxMain(const uint8_t* data, size_t len, GamepadState& out);

}  // namespace robot
