// PadHub: up to two game controllers, independent of the Bluetooth stack.
//
// The BLE driver (lib/robot_ble) reports connections, disconnections and decoded input; the hub
// decides everything else, on the main loop only (never inside a Bluetooth callback):
//
//   * Authorized pairing: a NEW controller is accepted only while the pairing window is open
//     (opened by a person: long-press of the robot's button or the `pair` command). Controllers
//     bonded before reconnect at any time and keep their player number.
//   * Player 1 drives (through MotorSafety, as DriveSource::Pad1); player 2 never drives.
//     An emergency stop (B in driving mode) is accepted from either controller.
//   * Input that stops arriving is treated as neutral after kReportStaleMs, on top of the
//     link-loss stop (disconnect) and MotorSafety's own 250 ms command timeout.
//   * Link statistics per controller: reports, report rate, longest gap, connects.
#pragma once
#include <stdint.h>

#include "gamepad.h"
#include "motor_safety.h"

namespace robot {

struct PadSlot {
  bool connected = false;
  uint64_t addr = 0;
  GamepadState state;
  PadEdges pending;            // edges collected since the last tick()
  uint32_t connectedAt = 0, lastReportAt = 0;
  uint32_t reports = 0, connects = 0, disconnects = 0;
  uint32_t maxGapMs = 0;       // longest silence between two reports while connected
  uint32_t lastGapMs = 0;
  int8_t battery = -1;         // percent, -1 = unknown
  int16_t rssi = 0;
  bool stale = false;
};

struct PadAct {
  int player = 0;
  PadAction action = PadAction::None;
};

class PadHub {
 public:
  static constexpr int kPlayers = PlayerSlots::kMax;
  static constexpr uint32_t kReportStaleMs = 1500;
  static constexpr uint32_t kPairingMs = 60000;
  static constexpr uint32_t kClearEStopHoldMs = 1000;

  // ---- pairing policy (authorized)
  void openPairing(uint32_t now, uint32_t ms = kPairingMs);
  void closePairing() { pairingUntil_ = 0; pairingOpen_ = false; }
  bool pairingOpen(uint32_t now) const;
  uint32_t pairingLeftMs(uint32_t now) const;
  bool acceptConnection(uint64_t addr, bool bonded, uint32_t now) const;
  bool wantsMoreControllers() const { return players_.count() < kPlayers; }

  // ---- events from the BLE driver (on the main loop)
  int onConnected(uint64_t addr, bool bonded, uint32_t now, MotorSafety* safety);  // player, 0 = refuse
  void onDisconnected(uint64_t addr, uint32_t now, MotorSafety* safety);
  void onReport(uint64_t addr, const GamepadState& s, uint32_t now);
  void setBattery(uint64_t addr, int percent);
  void setRssi(uint64_t addr, int rssi);
  void forgetAll();  // "pair new controllers": release both player numbers

  // ---- every loop: edges -> actions for this mode; player 1's stick -> MotorSafety (driving mode)
  int tick(uint32_t now, OpMode mode, MotorSafety* safety, PadAct* out, int max);

  const PadSlot& slot(int player) const { return slots_[(player < 1 || player > kPlayers) ? 0 : player - 1]; }
  int playerOf(uint64_t addr) const { return players_.playerOf(addr); }
  PadMapping& mapping() { return mapping_; }
  int connectedCount() const { return players_.count(); }

 private:
  static DriveSource sourceOf(int player) { return player == 1 ? DriveSource::Pad1 : DriveSource::Pad2; }

  PlayerSlots players_;
  PadSlot slots_[kPlayers];
  PadTracker trackers_[kPlayers];
  PadMapping mapping_;
  bool pairingOpen_ = false;
  uint32_t pairingUntil_ = 0;
  uint32_t aHeldSince_ = 0;
};

}  // namespace robot
