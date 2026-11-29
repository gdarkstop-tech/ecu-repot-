// Differential drive: joystick -> left/right wheel commands, with speed limits and smooth
// acceleration. Pure math, no hardware: MotorSafety (motor_safety.h) decides whether the result
// may reach the wheels at all, and a separate output stage (simulated in this phase) applies it.
//
// Wheel commands are in -1..1 (fraction of full PWM duty); + = forward. Stick input: x = steer
// (+ = right), y = throttle (+ = forward).
#pragma once
#include <stdint.h>

namespace robot {

struct WheelCmd {
  float left = 0, right = 0;
  bool zero() const { return left == 0 && right == 0; }
};

struct DriveLimits {
  float deadzone = 0.15f;      // stick radius that reads as exactly zero
  float normalMax = 0.55f;     // top speed with no trigger pressed
  float turboMax = 1.0f;       // RT fully pressed (raises the permitted speed proportionally)
  float precisionMax = 0.25f;  // LT pressed: slow, precise driving (wins over RT)
  float turnGain = 0.6f;       // how strongly the stick's x steers while moving
  float spinMax = 0.45f;       // cap for rotating in place (both wheels opposite)
  float accelPerSec = 1.6f;    // wheel command may grow by this much per second
  float decelPerSec = 3.5f;    // ...and shrink (brake) faster than it grows
};

// Arcade mix: throttle and steer -> wheels, ratio preserved when a wheel would exceed 1.
WheelCmd mixArcade(float throttle, float steer, float turnGain);

// Permitted top speed from the triggers (0..1 each): LT = precision, RT = up to turbo.
float speedCap(float lt, float rt, const DriveLimits& lim);

// The whole joystick path: dead zone, mix, speed cap; rotation in place when the stick is
// pushed only sideways. Non-finite inputs give zero.
WheelCmd wheelsFromStick(float x, float y, float lt, float rt, const DriveLimits& lim);

// Limits how fast each wheel command changes: accelerating up to accelPerSec, braking (moving
// toward zero) at decelPerSec; a direction change brakes to zero first.
class SlewLimiter {
 public:
  WheelCmd step(const WheelCmd& target, uint32_t dtMs, const DriveLimits& lim);
  void jumpTo(const WheelCmd& w) { cur_ = w; }  // safety stops are immediate, not smoothed
  void reset() { cur_ = WheelCmd(); }
  const WheelCmd& value() const { return cur_; }

 private:
  WheelCmd cur_;
};

}  // namespace robot
