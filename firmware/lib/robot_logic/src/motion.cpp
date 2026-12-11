#include "motion.h"

#include <math.h>
#include <string.h>
#include <strings.h>

namespace robot {

namespace {
inline bool reached(uint32_t now, uint32_t when) { return (int32_t)(now - when) >= 0; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float smooth01(float t) {
  t = clampf(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

const char* const kDriveNames[] = {"stop", "forward", "backward", "left", "right"};
const char* const kResultNames[] = {"ok", "motion_disabled", "not_armed", "cooldown", "obstacle", "no_sensor"};
const char* const kGestureNames[] = {"home", "nod", "wave"};
static_assert(sizeof(kDriveNames) / sizeof(kDriveNames[0]) == (size_t)Drive::kCount, "drive names");
static_assert(sizeof(kResultNames) / sizeof(kResultNames[0]) == (size_t)MoveResult::kCount, "result names");
static_assert(sizeof(kGestureNames) / sizeof(kGestureNames[0]) == (size_t)Gesture::kCount, "gesture names");
}  // namespace

const char* toString(Drive d) { return (size_t)d < (size_t)Drive::kCount ? kDriveNames[(size_t)d] : "?"; }
const char* toString(MoveResult r) {
  return (size_t)r < (size_t)MoveResult::kCount ? kResultNames[(size_t)r] : "?";
}
const char* toString(Gesture g) { return (size_t)g < (size_t)Gesture::kCount ? kGestureNames[(size_t)g] : "?"; }

bool parseDrive(const char* s, Drive& out) {
  if (!s) return false;
  struct Alias { const char* name; Drive d; };
  static const Alias kAliases[] = {{"stop", Drive::Stop},         {"halt", Drive::Stop},
                                   {"forward", Drive::Forward},   {"fwd", Drive::Forward},
                                   {"backward", Drive::Backward}, {"back", Drive::Backward},
                                   {"left", Drive::Left},         {"right", Drive::Right}};
  for (const Alias& a : kAliases) {
    if (strcasecmp(s, a.name) == 0) {
      out = a.d;
      return true;
    }
  }
  return false;
}

bool parseGesture(const char* s, Gesture& out) {
  if (!s) return false;
  for (size_t i = 0; i < (size_t)Gesture::kCount; i++) {
    if (strcasecmp(s, kGestureNames[i]) == 0) {
      out = (Gesture)i;
      return true;
    }
  }
  return false;
}

// ================================================================== wheels
void MotionController::begin(uint32_t now) {
  bootAt_ = lastTick_ = now;
  drive_ = Drive::Stop;
  curL_ = curR_ = 0;
  tgtL_ = tgtR_ = 0;
  braking_ = false;
  cooldownUntil_ = now;
  distance_ = -1;
  stopReason_ = "boot";
}

void MotionController::setTargets(int left, int right) {
  tgtL_ = left;
  tgtR_ = right;
}

MoveResult MotionController::command(Drive d, uint8_t speedPct, uint32_t durationMs, uint32_t now) {
  if (d == Drive::Stop) {
    stop(now, "stop");
    return MoveResult::Ok;
  }
  if (!enabled_) return MoveResult::Disabled;
  if ((uint32_t)(now - bootAt_) < cfg_.armDelayMs) return MoveResult::NotArmed;
  if (!reached(now, cooldownUntil_)) return MoveResult::Cooldown;
  if (d == Drive::Forward) {
    int dist = distanceMm(now);
    if (dist >= 0 && dist < cfg_.obstacleStopMm) return MoveResult::Obstacle;
    if (dist < 0 && cfg_.requireSensorForward) return MoveResult::NoSensor;
  }
  bool turn = d == Drive::Left || d == Drive::Right;
  int s = speedPct ? speedPct : (turn ? cfg_.turnSpeedPct : cfg_.defaultSpeedPct);
  if (s > cfg_.maxSpeedPct) s = cfg_.maxSpeedPct;
  uint32_t ms = durationMs ? durationMs : cfg_.defaultMoveMs;
  if (ms > cfg_.maxMoveMs) ms = cfg_.maxMoveMs;

  switch (d) {
    case Drive::Forward: setTargets(s, s); break;
    case Drive::Backward: setTargets(-s, -s); break;
    case Drive::Left: setTargets(-s, s); break;   // left wheel back, right wheel forward
    case Drive::Right: setTargets(s, -s); break;
    default: setTargets(0, 0); break;
  }
  braking_ = false;
  drive_ = d;
  endAt_ = now + ms;
  return MoveResult::Ok;
}

void MotionController::beginStop(uint32_t now, const char* reason, bool emergency) {
  bool wasMoving = drive_ != Drive::Stop || curL_ != 0 || curR_ != 0;
  drive_ = Drive::Stop;
  setTargets(0, 0);
  curL_ = curR_ = 0;
  if (wasMoving || emergency) {
    braking_ = true;
    brakeUntil_ = now + cfg_.brakeMs;
  }
  if (emergency) cooldownUntil_ = now + cfg_.cooldownMs;
  stopReason_ = reason ? reason : "stop";
}

void MotionController::stop(uint32_t now, const char* reason) { beginStop(now, reason, false); }
void MotionController::emergencyStop(uint32_t now, const char* reason) { beginStop(now, reason, true); }

void MotionController::setEnabled(bool on, uint32_t now) {
  if (!on && enabled_) stop(now, "disabled");
  enabled_ = on;
}

void MotionController::setDistance(int mm, uint32_t now) {
  distance_ = mm;
  distanceAt_ = now;
}

int MotionController::distanceMm(uint32_t now) const {
  if (distance_ < 0 || (uint32_t)(now - distanceAt_) > cfg_.distanceStaleMs) return -1;
  return distance_;
}

void MotionController::tick(uint32_t now) {
  uint32_t dt = now - lastTick_;
  if (dt > 200) dt = 200;  // after a stall, do not jump to full speed in one step
  lastTick_ = now;

  if (drive_ != Drive::Stop) {
    if (reached(now, endAt_)) {
      stop(now, "done");
    } else if (drive_ == Drive::Forward) {
      int dist = distanceMm(now);
      if (dist >= 0 && dist < cfg_.obstacleStopMm) stop(now, "obstacle");
      else if (dist < 0 && cfg_.requireSensorForward) stop(now, "no_sensor");
    }
  }
  if (drive_ != Drive::Stop) {
    float step = cfg_.rampMs ? 100.0f * dt / cfg_.rampMs : 200.0f;
    auto approach = [step](float& cur, int tgt) {
      float d = tgt - cur;
      cur += clampf(d, -step, step);
    };
    approach(curL_, tgtL_);
    approach(curR_, tgtR_);
  }
  if (braking_ && reached(now, brakeUntil_)) braking_ = false;
}

WheelOutput MotionController::output() const {
  WheelOutput o;
  if (braking_) {
    o.brake = true;
    return o;
  }
  int l = (int)lroundf(curL_), r = (int)lroundf(curR_);
  o.left = (int8_t)(cfg_.invertLeft ? -l : l);
  o.right = (int8_t)(cfg_.invertRight ? -r : r);
  return o;
}

bool MotionController::active() const { return drive_ != Drive::Stop || braking_; }

// ================================================================== servo
void ServoController::begin(uint32_t now) {
  bootAt_ = now;
  homed_ = attached_ = segment_ = false;
  queued_ = 0;
  pos_ = from_ = to_ = (float)clampDeg(cfg_.homeDeg);
}

void ServoController::setEnabled(bool on, uint32_t now) {
  enabled_ = on;
  if (!on) {
    attached_ = segment_ = false;
    queued_ = 0;
  } else if (!homed_ && (uint32_t)(now - bootAt_) >= cfg_.startDelayMs) {
    // enabled late: the next tick sends the first pulse (to the home position)
  }
}

int ServoController::clampDeg(int d) const {
  int lo = cfg_.minDeg < 0 ? 0 : cfg_.minDeg, hi = cfg_.maxDeg > 180 ? 180 : cfg_.maxDeg;
  if (hi < lo) hi = lo;
  return d < lo ? lo : (d > hi ? hi : d);
}

void ServoController::startSegment(float to, uint32_t now) {
  from_ = pos_;
  to_ = to;
  float dist = fabsf(to_ - from_);
  // smoothstep peaks at 1.5x the average speed: size the segment so the peak stays at degPerSec
  uint32_t ms = (uint32_t)(dist * 1500.0f / (cfg_.degPerSec ? cfg_.degPerSec : 1));
  segMs_ = ms ? ms : 1;
  segStart_ = now;
  segment_ = true;
  attached_ = true;
}

bool ServoController::moveTo(int deg, uint32_t now) {
  if (!enabled_) return false;
  int c = clampDeg(deg);
  queued_ = 0;
  if (!homed_) {
    queue_[0] = (int16_t)c;  // runs once the start delay is over
    queued_ = 1;
  } else {
    startSegment((float)c, now);
  }
  return c == deg;
}

void ServoController::gesture(Gesture g, uint32_t now) {
  if (!enabled_) return;
  int h = clampDeg(cfg_.homeDeg);
  int16_t frames[8];
  uint8_t n = 0;
  switch (g) {
    case Gesture::Nod: {
      const int16_t k[] = {15, -10, 0};
      for (int16_t d : k) frames[n++] = (int16_t)clampDeg(h + d);
      break;
    }
    case Gesture::Wave: {
      const int16_t k[] = {30, -30, 30, 0};
      for (int16_t d : k) frames[n++] = (int16_t)clampDeg(h + d);
      break;
    }
    case Gesture::Home:
    default:
      frames[n++] = (int16_t)h;
      break;
  }
  queued_ = 0;
  if (!homed_) {
    for (uint8_t i = 0; i < n; i++) queue_[queued_++] = frames[i];
    return;
  }
  startSegment(frames[0], now);
  for (uint8_t i = 1; i < n; i++) queue_[queued_++] = frames[i];
}

void ServoController::tick(uint32_t now) {
  if (!enabled_) return;
  if (!homed_) {
    if ((uint32_t)(now - bootAt_) < cfg_.startDelayMs) return;
    homed_ = true;
    pos_ = (float)clampDeg(cfg_.homeDeg);  // the first pulse puts it at home
    attached_ = true;
    arrivedAt_ = now;
    if (queued_) {
      int16_t first = queue_[0];
      for (uint8_t i = 1; i < queued_; i++) queue_[i - 1] = queue_[i];
      queued_--;
      startSegment(first, now);
    }
  }
  if (segment_) {
    float t = (float)(now - segStart_) / segMs_;
    if (t >= 1.0f) {
      pos_ = to_;
      segment_ = false;
      arrivedAt_ = now;
      if (queued_) {
        int16_t next = queue_[0];
        for (uint8_t i = 1; i < queued_; i++) queue_[i - 1] = queue_[i];
        queued_--;
        startSegment(next, now);
      }
    } else {
      pos_ = from_ + (to_ - from_) * smooth01(t);
    }
  }
  attached_ = segment_ || (uint32_t)(now - arrivedAt_) < cfg_.holdMs;
}

uint16_t ServoController::pulseUs() const {
  if (!attached_) return 0;
  float p = clampf(pos_, 0.0f, 180.0f);
  return (uint16_t)lroundf(cfg_.minPulseUs + (cfg_.maxPulseUs - cfg_.minPulseUs) * p / 180.0f);
}

}  // namespace robot
