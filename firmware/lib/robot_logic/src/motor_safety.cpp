#include "motor_safety.h"

#include <math.h>
#include <string.h>

namespace robot {

namespace {
const char* const kSources[] = {"none", "pad1", "pad2", "voice", "app", "console"};
const char* const kStates[] = {"init", "locked", "estop", "game", "wait_neutral", "ready", "driving"};
const char* const kReasons[] = {"none",    "init",         "not_authorized", "estop",         "game_mode", "timeout",
                                "disconnected", "obstacle", "range_unsafe",   "invalid_input", "released"};
const char* const kSubmits[] = {"accepted", "locked",   "estopped",    "game_mode",
                                "need_neutral", "conflict", "not_allowed", "invalid"};
static_assert(sizeof(kSources) / sizeof(*kSources) == (size_t)DriveSource::kCount, "sources");
static_assert(sizeof(kStates) / sizeof(*kStates) == (size_t)SafetyState::kCount, "states");
static_assert(sizeof(kReasons) / sizeof(*kReasons) == (size_t)StopReason::kCount, "reasons");
static_assert(sizeof(kSubmits) / sizeof(*kSubmits) == (size_t)Submit::kCount, "submits");

inline bool inRange(float v, float lo, float hi) { return isfinite(v) && v >= lo && v <= hi; }
}  // namespace

const char* toString(DriveSource s) { return (size_t)s < (size_t)DriveSource::kCount ? kSources[(size_t)s] : "?"; }
const char* toString(SafetyState s) { return (size_t)s < (size_t)SafetyState::kCount ? kStates[(size_t)s] : "?"; }
const char* toString(StopReason r) { return (size_t)r < (size_t)StopReason::kCount ? kReasons[(size_t)r] : "?"; }
const char* toString(Submit s) { return (size_t)s < (size_t)Submit::kCount ? kSubmits[(size_t)s] : "?"; }

bool parseDriveSource(const char* s, DriveSource& out) {
  for (size_t i = 1; i < (size_t)DriveSource::kCount; i++)
    if (strcmp(s, kSources[i]) == 0) {
      out = (DriveSource)i;
      return true;
    }
  return false;
}

void MotorSafety::begin(uint32_t now) {
  initDone_ = authorized_ = estop_ = game_ = false;
  owner_ = DriveSource::None;
  forgetNeutral();
  out_.reset();
  lastUpdate_ = now;
  lastStop_ = StopReason::Init;
  lastStopAt_ = now;
}

void MotorSafety::finishInit(uint32_t now) {
  initDone_ = true;
  lastUpdate_ = now;
}

void MotorSafety::halt(StopReason why, uint32_t now, bool requireNeutralAll) {
  out_.reset();  // immediate: a safety stop is never smoothed
  owner_ = DriveSource::None;
  ownerNeutral_ = true;
  if (requireNeutralAll) forgetNeutral();
  if (why != lastStop_ || !stopEvent_) stopEvent_ = true;
  lastStop_ = why;
  lastStopAt_ = now;
}

void MotorSafety::setAuthorized(bool on, uint32_t now) {
  if (on == authorized_) return;
  authorized_ = on;
  halt(on ? StopReason::None : StopReason::NotAuthorized, now, true);
  if (on) stopEvent_ = false;
}

void MotorSafety::setGameMode(bool on, uint32_t now) {
  if (on == game_) return;
  game_ = on;
  halt(StopReason::GameMode, now, true);  // entering or leaving: neutral first
}

void MotorSafety::onSourceConnected(DriveSource s, uint32_t now) {
  (void)now;
  neutralSeen_ &= ~sourceBit(s);
}

void MotorSafety::onSourceDisconnected(DriveSource s, uint32_t now) {
  neutralSeen_ &= ~sourceBit(s);
  if (owner_ == s) halt(StopReason::Disconnected, now, false);
}

void MotorSafety::emergencyStop(DriveSource from, uint32_t now) {
  (void)from;
  estop_ = true;
  halt(StopReason::EStop, now, true);
}

bool MotorSafety::clearEmergencyStop(uint32_t now) {
  if (!estop_) return false;
  estop_ = false;
  forgetNeutral();
  lastUpdate_ = now;
  return true;
}

void MotorSafety::stop(uint32_t now) { halt(StopReason::Released, now, true); }

bool MotorSafety::isNeutral(const DriveRequest& r) const {
  return sqrtf(r.x * r.x + r.y * r.y) <= cfg_.limits.deadzone;
}

Submit MotorSafety::submit(const DriveRequest& r, uint32_t now) {
  if (!inRange(r.x, -1.0f, 1.0f) || !inRange(r.y, -1.0f, 1.0f) || !inRange(r.lt, 0.0f, 1.0f) ||
      !inRange(r.rt, 0.0f, 1.0f) || r.src == DriveSource::None || (size_t)r.src >= (size_t)DriveSource::kCount) {
    if (owner_ == r.src && r.src != DriveSource::None) halt(StopReason::InvalidInput, now, false);
    return Submit::Invalid;
  }
  if (!(cfg_.allowedSources & sourceBit(r.src))) return Submit::NotAllowed;
  if (!initDone_ || !authorized_) return Submit::Locked;
  if (estop_) return Submit::EStopped;
  if (game_) return Submit::GameMode;

  bool neutral = isNeutral(r);
  uint32_t bit = sourceBit(r.src);
  if (!(neutralSeen_ & bit)) {
    if (!neutral) return Submit::NeedNeutral;
    neutralSeen_ |= bit;  // armed for this source
  }
  if (owner_ != DriveSource::None && owner_ != r.src) {
    return neutral ? Submit::Accepted : Submit::Conflict;  // a neutral stick is harmless
  }
  if (owner_ == DriveSource::None) {
    if (neutral) return Submit::Accepted;  // nothing to do until someone actually drives
    owner_ = r.src;
  }
  // The owner's command.
  if (neutral) {
    if (!ownerNeutral_) ownerNeutralSince_ = now;
    ownerNeutral_ = true;
  } else {
    ownerNeutral_ = false;
  }
  cmd_ = r;
  cmdAt_ = now;
  return Submit::Accepted;
}

WheelCmd MotorSafety::update(uint32_t now, const DistanceMonitor* range) {
  uint32_t dt = now - lastUpdate_;
  lastUpdate_ = now;
  forwardBlocked_ = false;
  SafetyState st = state();
  if (st == SafetyState::Init || st == SafetyState::Locked || st == SafetyState::EStop ||
      st == SafetyState::GameLock || owner_ == DriveSource::None) {
    out_.reset();
    return out_.value();
  }
  if ((uint32_t)(now - cmdAt_) > cfg_.commandTimeoutMs) {  // no fresh command: stop, and neutral first
    neutralSeen_ &= ~sourceBit(owner_);
    halt(StopReason::Timeout, now, false);
    return out_.value();
  }
  if (ownerNeutral_ && (uint32_t)(now - ownerNeutralSince_) >= cfg_.ownerReleaseMs && out_.value().zero()) {
    owner_ = DriveSource::None;  // let another source drive
    return out_.value();
  }

  WheelCmd target = wheelsFromStick(cmd_.x, cmd_.y, cmd_.lt, cmd_.rt, cfg_.limits);
  bool wantsForward = target.left + target.right > 0.001f;
  bool safe = range != nullptr && range->forwardSafe(now);
  if (wantsForward && !safe) {
    // Remove the forward part; turning in place stays possible.
    target = wheelsFromStick(cmd_.x, 0.0f, cmd_.lt, cmd_.rt, cfg_.limits);
    forwardBlocked_ = true;
    StopReason why = range && range->state(now) == RangeState::Obstacle ? StopReason::Obstacle : StopReason::RangeUnsafe;
    if (lastStop_ != why || (uint32_t)(now - lastStopAt_) > 1000) {
      stopEvent_ = true;
      lastStop_ = why;
    }
    lastStopAt_ = now;
    // Any forward motion already under way stops at once.
    WheelCmd cur = out_.value();
    if (cur.left + cur.right > 0) out_.jumpTo(WheelCmd());
  }
  return out_.step(target, dt, cfg_.limits);
}

SafetyState MotorSafety::state() const {
  if (!initDone_) return SafetyState::Init;
  if (estop_) return SafetyState::EStop;
  if (game_) return SafetyState::GameLock;
  if (!authorized_) return SafetyState::Locked;
  if (owner_ != DriveSource::None && !out_.value().zero()) return SafetyState::Driving;
  return neutralSeen_ ? SafetyState::Ready : SafetyState::WaitNeutral;
}

bool MotorSafety::takeStopEvent(StopReason& why) {
  if (!stopEvent_) return false;
  stopEvent_ = false;
  why = lastStop_;
  return true;
}

}  // namespace robot
