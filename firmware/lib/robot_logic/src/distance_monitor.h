// Distance monitor: turns raw VL53L0X readings into a decision the motor safety layer can trust.
//
//   Clear     a fresh, filtered reading above the clear threshold (or "no target in range"
//             seen several times in a row)
//   Obstacle  a fresh reading below the obstacle threshold (hysteresis in between)
//   Stale     no good reading for staleMs — NOT proof that the path is clear
//   Fault     sensor absent, or several errors in a row
//   Unknown   no reading yet
//
// Only Clear allows forward movement. Readings are filtered with a median of three, so one
// stray value can neither stop the robot nor clear a real obstacle.
#pragma once
#include <stdint.h>

namespace robot {

enum class RangeState : uint8_t { Unknown, Clear, Obstacle, Stale, Fault, kCount };
const char* toString(RangeState s);

struct RangeConfig {
  uint16_t obstacleMm = 150;  // below: obstacle
  uint16_t clearMm = 180;     // above: clear (between the two: keep the previous decision)
  uint16_t minValidMm = 25;   // below this the sensor cannot measure: treated as an obstacle
  uint16_t maxRangeMm = 1200; // at or above: "nothing close" (the VL53L0X default mode reaches ~1.2 m)
  uint32_t staleMs = 250;     // no good reading for this long -> Stale
  uint8_t faultAfter = 5;     // consecutive errors -> Fault
  uint8_t farConfirm = 3;     // consecutive "no target" readings before that counts as Clear
};

class DistanceMonitor {
 public:
  static constexpr uint16_t kFar = 0xFFFF;      // mm() when nothing is in range
  static constexpr uint16_t kTimeoutRaw = 0xFFFF;  // what the driver reports on an I2C timeout

  explicit DistanceMonitor(const RangeConfig& cfg = RangeConfig()) : cfg_(cfg) {}
  void configure(const RangeConfig& cfg) { cfg_ = cfg; }
  const RangeConfig& config() const { return cfg_; }

  void setPresent(bool present);                // sensor found at boot (or lost)
  void onReading(uint16_t rawMm, uint32_t now); // raw driver value (>= 8190 = out of range)
  void onError(uint32_t now);                   // I2C error or timeout

  RangeState state(uint32_t now) const;
  bool forwardSafe(uint32_t now) const { return state(now) == RangeState::Clear; }
  bool present() const { return present_; }
  uint16_t mm() const { return mm_; }          // filtered distance, kFar, or 0 if unknown
  uint32_t lastGoodAt() const { return lastGoodAt_; }
  uint32_t readings() const { return readings_; }
  uint32_t errors() const { return totalErrors_; }
  // True once each time an obstacle appears (for a surprised face); clears on read.
  bool takeObstacleEdge();

 private:
  void classify(uint32_t now);

  RangeConfig cfg_;
  bool present_ = false;
  uint16_t window_[3] = {0, 0, 0};
  uint8_t filled_ = 0, next_ = 0;
  uint8_t farRun_ = 0;
  uint8_t errorRun_ = 0;
  uint16_t mm_ = 0;
  RangeState decided_ = RangeState::Unknown;  // Clear / Obstacle / Unknown from good readings
  bool haveGood_ = false;
  uint32_t lastGoodAt_ = 0;
  uint32_t readings_ = 0, totalErrors_ = 0;
  bool edge_ = false;
};

}  // namespace robot
