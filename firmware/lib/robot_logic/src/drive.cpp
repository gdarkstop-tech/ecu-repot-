#include "drive.h"

#include <math.h>

namespace robot {
namespace {

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline bool finite(float v) { return isfinite(v); }

float slewOne(float cur, float target, float dt, const DriveLimits& lim) {
  // Moving toward zero (or across it) is braking; moving away from zero is accelerating.
  bool braking = (cur > 0 && target < cur) || (cur < 0 && target > cur);
  if (braking) {
    float step = lim.decelPerSec * dt;
    float goal = (cur > 0 && target < 0) || (cur < 0 && target > 0) ? 0.0f : target;  // stop first
    if (fabsf(goal - cur) <= step) return goal;
    return cur + (goal > cur ? step : -step);
  }
  float step = lim.accelPerSec * dt;
  if (fabsf(target - cur) <= step) return target;
  return cur + (target > cur ? step : -step);
}

}  // namespace

WheelCmd mixArcade(float throttle, float steer, float turnGain) {
  WheelCmd w;
  if (!finite(throttle) || !finite(steer) || !finite(turnGain)) return w;
  float t = clampf(throttle, -1, 1), s = clampf(steer, -1, 1) * clampf(turnGain, 0, 1);
  float l = t + s, r = t - s;
  float m = fmaxf(fabsf(l), fabsf(r));
  if (m > 1.0f) {  // keep the curve's shape: scale both wheels down together
    l /= m;
    r /= m;
  }
  w.left = l;
  w.right = r;
  return w;
}

float speedCap(float lt, float rt, const DriveLimits& lim) {
  lt = finite(lt) ? clampf(lt, 0, 1) : 0;
  rt = finite(rt) ? clampf(rt, 0, 1) : 0;
  if (lt > 0.3f) return lim.precisionMax;  // precision always wins: the safer choice
  return lim.normalMax + (lim.turboMax - lim.normalMax) * rt;
}

WheelCmd wheelsFromStick(float x, float y, float lt, float rt, const DriveLimits& lim) {
  WheelCmd w;
  if (!finite(x) || !finite(y)) return w;
  x = clampf(x, -1, 1);
  y = clampf(y, -1, 1);
  // Radial dead zone, rescaled so full deflection still reaches 1.
  float mag = sqrtf(x * x + y * y);
  if (mag <= lim.deadzone) return w;
  float scaled = fminf(1.0f, (mag - lim.deadzone) / (1.0f - lim.deadzone));
  x = x / mag * scaled;
  y = y / mag * scaled;
  float cap = speedCap(lt, rt, lim);
  if (fabsf(y) < 0.1f) {  // pushed sideways only: rotate in place
    float spin = x * fminf(cap, lim.spinMax);
    w.left = spin;
    w.right = -spin;
    return w;
  }
  w = mixArcade(y, x, lim.turnGain);
  w.left *= cap;
  w.right *= cap;
  return w;
}

WheelCmd SlewLimiter::step(const WheelCmd& target, uint32_t dtMs, const DriveLimits& lim) {
  float dt = dtMs > 200 ? 0.2f : dtMs / 1000.0f;  // a stalled loop never causes a jump
  cur_.left = slewOne(cur_.left, target.left, dt, lim);
  cur_.right = slewOne(cur_.right, target.right, dt, lim);
  return cur_;
}

}  // namespace robot
