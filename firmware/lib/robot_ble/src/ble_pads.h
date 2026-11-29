// Up to two Xbox Wireless Controllers over Bluetooth LE (NimBLE-Arduino 2.5 on Arduino core 2.0.17).
//
// Threads: connecting, securing (bonding) and service discovery block, so they run in a small
// FreeRTOS task ("blepads", core 0). Input notifications arrive in NimBLE's host task and are
// copied into a lock-protected mailbox per controller. The main loop only reads: pollEvent() for
// connect/disconnect/battery/RSSI news and latest() for the newest report. Nothing here blocks
// the loop, and the motor-safety decisions are made by PadHub/MotorSafety on the loop.
//
// Pairing policy: the driver connects to a controller that is already BONDED, or — only while
// allowNew(true) — to a new device that advertises as a gamepad (HID service 0x1812, appearance
// "gamepad" or a name containing "Xbox"). The loop may still refuse it (disconnect()).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace robot {

struct BlePadEvent {
  enum class Type : uint8_t { Connected, Disconnected, Battery, Rssi, Info };
  Type type = Type::Info;
  uint8_t slot = 0;         // driver connection slot (0/1); not the player number
  uint64_t addr = 0;
  bool bonded = false;      // Connected: bonded (encrypted, keys stored)
  int value = 0;            // Battery %, RSSI dBm, Disconnected: HCI reason
  uint16_t interval = 0;    // Connected: connection interval, 1.25 ms units
  uint16_t latency = 0;
  uint16_t timeout = 0;     // supervision timeout, 10 ms units
  char text[32] = {0};      // Info: "connect_failed", "secure_failed", "no_hid_service", ...
};

struct BlePadReport {
  uint64_t addr = 0;
  uint32_t seq = 0;         // +1 per main input report
  uint8_t main[20] = {0};
  uint8_t mainLen = 0;
  uint8_t mainId = 0;
  uint32_t auxSeq = 0;      // other input reports (1708: Xbox button)
  uint8_t aux[8] = {0};
  uint8_t auxLen = 0;
  uint8_t auxId = 0;
  uint32_t count = 0;       // all input notifications
  uint32_t lastAt = 0;      // millis() of the last one
  uint32_t maxGap = 0;      // longest gap between two (measured where they arrive)
};

class BlePads {
 public:
  static constexpr int kSlots = 2;
  bool begin(const char* deviceName);
  void allowNew(bool on);       // a person opened the pairing window
  void setWanted(bool more);    // keep scanning for (more) controllers
  bool pollEvent(BlePadEvent& ev);
  bool latest(int slot, BlePadReport& out);  // snapshot of one mailbox (false = slot unused)
  void disconnect(uint64_t addr);
  void forgetAll();             // disconnect everything and delete all bonds
  bool scanning() const;
  int bonds() const;
  uint32_t taskStackFree() const;  // bytes never used by the BLE task (high-water mark)
};

}  // namespace robot
