// Movement logic: two driven wheels (DRV8833) and one MG90S servo. Portable (no Arduino), so
// every safety rule below is unit-tested on the host (test/test_motion). The hardware layer
// (robot_hw/hw_motion) only turns WheelOutput / pulse widths into PWM.
//
// Safety rules (MotionController):
//   - Nothing moves unless commanded, and never during the first armDelayMs after boot.
//   - Movement is off until enabled (setting `motion on`); turning it off stops at once.
//   - Every command is time-bounded: it ends by itself after its duration (capped at maxMoveMs).
//     There is no "drive until told otherwise".
//   - Speed is capped (maxSpeedPct) and ramped (rampMs), which limits inrush current: TT motors
//     starting at full voltage pull ~1 A each and can brown out a shared supply.
//   - Forward is refused, and a forward move is braked, when a fresh distance reading is closer
//     than obstacleStopMm. A stale or missing reading is "unknown" (allowed unless
//     requireSensorForward).
//   - emergencyStop() brakes at once and refuses new moves for cooldownMs.
//   - A stop brakes for brakeMs (both driver inputs high), then coasts (both low).
//   - None of this depends on the network: tick() runs in the main loop, and the hardware layer
//     cuts the outputs if tick() stops being called (hw_motion's watchdog).
#pragma once
#include <stdint.h>

namespace robot {

enum class Drive : uint8_t { Stop = 0, Forward, Backward, Left, Right, kCount };
const char* toString(Drive d);
bool parseDrive(const char* s, Drive& out);  // also accepts "back", "fwd", "halt"

enum class MoveResult : uint8_t {
  Ok = 0,
  Disabled,     // setting `motion off`
  NotArmed,     // still within armDelayMs after boot
  Cooldown,     // just after an emergency stop
  Obstacle,     // forward with something closer than obstacleStopMm
  NoSensor,     // forward with requireSensorForward and no fresh reading
  kCount
};
const char* toString(MoveResult r);

struct MotionConfig {
  uint8_t maxSpeedPct = 80;
  uint8_t defaultSpeedPct = 60;
  uint8_t turnSpeedPct = 55;          // in-place turns: one wheel forward, one back
  uint32_t defaultMoveMs = 800;
  uint32_t maxMoveMs = 3000;
  uint32_t rampMs = 300;              // 0 -> 100 % takes this long
  uint32_t brakeMs = 150;
  uint32_t cooldownMs = 1000;         // after an emergency stop
  uint32_t armDelayMs = 3000;         // after boot
  uint16_t obstacleStopMm = 150;
  uint32_t distanceStaleMs = 400;
  bool requireSensorForward = false;
  bool invertLeft = false;            // a motor wired the other way round
  bool invertRight = false;
};

// -100..100 per wheel (positive = that wheel drives the robot forward), or brake.
struct WheelOutput {
  int8_t left = 0;
  int8_t right = 0;
  bool brake = false;
};

class MotionController {
 public:
  explicit MotionController(const MotionConfig& cfg = MotionConfig()) : cfg_(cfg) {}

  void begin(uint32_t now);
  // speedPct 0 = default for that kind of move; durationMs 0 = defaultMoveMs. Stop always works.
  MoveResult command(Drive d, uint8_t speedPct, uint32_t durationMs, uint32_t now);
  void stop(uint32_t now, const char* reason = "stop");
  void emergencyStop(uint32_t now, const char* reason);
  void setEnabled(bool on, uint32_t now);
  // Latest distance ahead in mm; negative = no reading (sensor absent or failed).
  void setDistance(int mm, uint32_t now);
  void tick(uint32_t now);

  WheelOutput output() const;
  bool enabled() const { return enabled_; }
  bool active() const;  // wheels turning or braking: the microphone should not listen
  Drive drive() const { return drive_; }
  const char* lastStopReason() const { return stopReason_; }
  int distanceMm(uint32_t now) const;  // -1 when unknown or stale
  const MotionConfig& config() const { return cfg_; }
  MotionConfig& config() { return cfg_; }

 private:
  void setTargets(int left, int right);
  void beginStop(uint32_t now, const char* reason, bool emergency);

  MotionConfig cfg_;
  bool enabled_ = false;
  uint32_t bootAt_ = 0;
  Drive drive_ = Drive::Stop;
  uint32_t endAt_ = 0;
  float curL_ = 0, curR_ = 0;   // -100..100, ramped
  int tgtL_ = 0, tgtR_ = 0;
  uint32_t lastTick_ = 0;
  bool braking_ = false;
  uint32_t brakeUntil_ = 0;
  uint32_t cooldownUntil_ = 0;
  int distance_ = -1;
  uint32_t distanceAt_ = 0;
  const char* stopReason_ = "boot";
};

// ------------------------------------------------------------------ servo
enum class Gesture : uint8_t { Home = 0, Nod, Wave, kCount };
const char* toString(Gesture g);
bool parseGesture(const char* s, Gesture& out);

struct ServoConfig {
  int16_t minDeg = 30;      // mechanical limits of the robot body: set them before enabling
  int16_t maxDeg = 150;
  int16_t homeDeg = 90;
  uint16_t degPerSec = 120; // eased, never faster than this on average
  uint32_t startDelayMs = 2000;  // no pulse until the supplies have settled after boot
  uint32_t holdMs = 500;    // keep driving after arriving, then stop the pulses (no buzzing)
  uint16_t minPulseUs = 500;     // MG90S: ~500 us = 0 deg, ~2400 us = 180 deg
  uint16_t maxPulseUs = 2400;
};

class ServoController {
 public:
  explicit ServoController(const ServoConfig& cfg = ServoConfig()) : cfg_(cfg) {}

  void begin(uint32_t now);
  void setEnabled(bool on, uint32_t now);
  // Clamped to [minDeg, maxDeg]; returns false when it had to clamp (the move still happens).
  bool moveTo(int deg, uint32_t now);
  void gesture(Gesture g, uint32_t now);
  void tick(uint32_t now);

  bool enabled() const { return enabled_; }
  bool attached() const { return attached_; }   // pulses being sent
  uint16_t pulseUs() const;                     // 0 = no pulse
  float angle() const { return pos_; }
  bool moving() const { return segment_ || queued_ > 0; }
  const ServoConfig& config() const { return cfg_; }
  ServoConfig& config() { return cfg_; }

 private:
  int clampDeg(int d) const;
  void startSegment(float to, uint32_t now);

  ServoConfig cfg_;
  bool enabled_ = false;
  uint32_t bootAt_ = 0;
  bool homed_ = false;
  bool attached_ = false;
  float pos_ = 90;
  bool segment_ = false;
  float from_ = 90, to_ = 90;
  uint32_t segStart_ = 0, segMs_ = 0;
  uint32_t arrivedAt_ = 0;
  int16_t queue_[8] = {0};
  uint8_t queued_ = 0;
};

}  // namespace robot
