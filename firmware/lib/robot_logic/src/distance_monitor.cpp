#include "distance_monitor.h"

namespace robot {

const char* toString(RangeState s) {
  static const char* const kNames[] = {"unknown", "clear", "obstacle", "stale", "fault"};
  return (unsigned)s < (unsigned)RangeState::kCount ? kNames[(unsigned)s] : "?";
}

void DistanceMonitor::setPresent(bool present) {
  present_ = present;
  if (!present) {
    haveGood_ = false;
    filled_ = 0;
    farRun_ = 0;
    decided_ = RangeState::Unknown;
    mm_ = 0;
  }
}

void DistanceMonitor::onError(uint32_t now) {
  (void)now;
  totalErrors_++;
  if (errorRun_ < 255) errorRun_++;
}

void DistanceMonitor::onReading(uint16_t raw, uint32_t now) {
  if (raw == kTimeoutRaw) {  // the driver timed out: an error, not a distance
    onError(now);
    return;
  }
  readings_++;
  errorRun_ = 0;
  if (raw >= cfg_.maxRangeMm) {  // no target in range (the VL53L0X reports 8190/8191)
    filled_ = 0;
    if (farRun_ < 255) farRun_++;
    if (farRun_ >= cfg_.farConfirm) {
      mm_ = kFar;
      haveGood_ = true;
      lastGoodAt_ = now;
      decided_ = RangeState::Clear;
    }
    return;
  }
  farRun_ = 0;
  uint16_t v = raw < cfg_.minValidMm ? 0 : raw;  // too close to measure = touching
  window_[next_] = v;
  next_ = (uint8_t)((next_ + 1) % 3);
  if (filled_ < 3) filled_++;
  haveGood_ = true;
  lastGoodAt_ = now;
  classify(now);
}

void DistanceMonitor::classify(uint32_t now) {
  (void)now;
  uint16_t m;
  if (filled_ < 3) {  // not enough for a median yet: use the closest value (conservative)
    m = window_[0];
    for (uint8_t i = 1; i < filled_; i++)
      if (window_[i] < m) m = window_[i];
  } else {
    uint16_t a = window_[0], b = window_[1], c = window_[2];
    m = a > b ? (b > c ? b : (a > c ? c : a)) : (a > c ? a : (b > c ? c : b));
  }
  mm_ = m;
  RangeState before = decided_;
  if (m < cfg_.obstacleMm) decided_ = RangeState::Obstacle;
  else if (m > cfg_.clearMm) decided_ = RangeState::Clear;
  else if (decided_ != RangeState::Clear) decided_ = RangeState::Obstacle;  // in the band: stay cautious
  if (decided_ == RangeState::Obstacle && before != RangeState::Obstacle) edge_ = true;
}

RangeState DistanceMonitor::state(uint32_t now) const {
  if (!present_ || errorRun_ >= cfg_.faultAfter) return RangeState::Fault;
  if (!haveGood_) return RangeState::Unknown;
  if ((int32_t)(now - lastGoodAt_) > (int32_t)cfg_.staleMs) return RangeState::Stale;
  return decided_;
}

bool DistanceMonitor::takeObstacleEdge() {
  bool e = edge_;
  edge_ = false;
  return e;
}

}  // namespace robot
