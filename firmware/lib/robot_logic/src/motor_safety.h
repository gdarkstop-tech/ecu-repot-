// Motor safety manager: the ONLY path from a drive request to the wheels.
//
// It runs locally on the robot, every loop, and never waits for the network: a slow or missing
// AI gateway, Bluetooth hiccup or game cannot keep the motors running. Rules (all unit-tested):
//
//   * Outputs are zero during firmware start-up (Init) and until physical motor control is
//     explicitly authorized (Locked). In this prototype the output stage is SIMULATED.
//   * Emergency stop has the highest priority, is accepted from any source, latches, and needs
//     an explicit clear plus a neutral stick before driving again.
//   * Game mode disables the motors (GameLock).
//   * A source must show a neutral stick after it (re)connects, after a timeout, an e-stop, a
//     change of authorization or leaving a game, before its input can move the robot.
//   * Commands older than commandTimeoutMs (250 ms) stop the motors at once.
//   * One owner at a time: while one source drives, the others cannot (no conflicting commands).
//     Controller 2 is not allowed to drive at all by default (allowedSources).
//   * Forward motion is allowed only while the distance monitor says Clear; Stale, Unknown,
//     Fault and Obstacle all block it (reversing and turning in place stay possible).
//   * Speed limits and smooth acceleration come from DriveLimits; safety stops are immediate.
#pragma once
#include <stdint.h>

#include "distance_monitor.h"
#include "drive.h"

namespace robot {

enum class DriveSource : uint8_t { None, Pad1, Pad2, Voice, App, Console, kCount };
enum class SafetyState : uint8_t { Init, Locked, EStop, GameLock, WaitNeutral, Ready, Driving, kCount };
enum class StopReason : uint8_t {
  None, Init, NotAuthorized, EStop, GameMode, Timeout, Disconnected, Obstacle, RangeUnsafe, InvalidInput,
  Released, kCount
};
enum class Submit : uint8_t { Accepted, Locked, EStopped, GameMode, NeedNeutral, Conflict, NotAllowed, Invalid, kCount };

const char* toString(DriveSource s);
const char* toString(SafetyState s);
const char* toString(StopReason r);
const char* toString(Submit s);
bool parseDriveSource(const char* s, DriveSource& out);

constexpr uint32_t sourceBit(DriveSource s) { return 1u << (uint32_t)s; }

struct DriveRequest {
  DriveSource src = DriveSource::None;
  float x = 0, y = 0;    // stick: x steer (+ right), y throttle (+ forward), -1..1
  float lt = 0, rt = 0;  // triggers 0..1 (precision / turbo)
};

struct SafetyConfig {
  uint32_t commandTimeoutMs = 250;
  uint32_t ownerReleaseMs = 600;  // owner neutral this long -> another source may drive
  uint32_t allowedSources = sourceBit(DriveSource::Pad1) | sourceBit(DriveSource::Voice) |
                            sourceBit(DriveSource::App) | sourceBit(DriveSource::Console);
  DriveLimits limits;
};

class MotorSafety {
 public:
  explicit MotorSafety(const SafetyConfig& cfg = SafetyConfig()) : cfg_(cfg) {}

  void begin(uint32_t now);       // Init: everything off
  void finishInit(uint32_t now);  // firmware ready (outputs still need authorization)
  void setAuthorized(bool on, uint32_t now);
  void setGameMode(bool on, uint32_t now);
  void onSourceConnected(DriveSource s, uint32_t now);
  void onSourceDisconnected(DriveSource s, uint32_t now);
  void emergencyStop(DriveSource from, uint32_t now);  // any source, any state
  bool clearEmergencyStop(uint32_t now);
  void stop(uint32_t now);  // a normal "stop moving" (not latched)

  Submit submit(const DriveRequest& r, uint32_t now);
  // Call every loop. Returns the wheel command allowed right now (zero when anything is unsafe).
  WheelCmd update(uint32_t now, const DistanceMonitor* range);

  SafetyState state() const;
  StopReason lastStop() const { return lastStop_; }
  uint32_t lastStopAt() const { return lastStopAt_; }
  DriveSource owner() const { return owner_; }
  bool authorized() const { return authorized_; }
  bool forwardBlocked() const { return forwardBlocked_; }
  const WheelCmd& output() const { return out_.value(); }
  const SafetyConfig& config() const { return cfg_; }
  // True once per new stop reason (for faces / events); clears on read.
  bool takeStopEvent(StopReason& why);

 private:
  void halt(StopReason why, uint32_t now, bool requireNeutralAll);
  void forgetNeutral() { neutralSeen_ = 0; }
  bool isNeutral(const DriveRequest& r) const;

  SafetyConfig cfg_;
  bool initDone_ = false, authorized_ = false, estop_ = false, game_ = false;
  uint32_t neutralSeen_ = 0;  // bit per source
  DriveSource owner_ = DriveSource::None;
  DriveRequest cmd_;          // owner's latest request
  uint32_t cmdAt_ = 0, ownerNeutralSince_ = 0;
  bool ownerNeutral_ = true;
  uint32_t lastUpdate_ = 0;
  SlewLimiter out_;
  bool forwardBlocked_ = false;
  StopReason lastStop_ = StopReason::Init;
  uint32_t lastStopAt_ = 0;
  bool stopEvent_ = false;
};

}  // namespace robot
