// VL53L0X time-of-flight distance sensor on the shared I2C bus (GPIO8/9, address 0x29).
//
// Non-blocking: the sensor measures continuously (~33 ms per reading); poll() only checks the
// "result ready" flag and reads the value when there is one, so the OLED, audio and network
// are never held up. The robot's DistanceMonitor (robot_logic) filters the readings and decides
// what is safe; this class only talks to the chip. XSHUT (GPIO14) is not used: the breakout's
// own pull-up keeps the sensor on.
#pragma once
#include <stdint.h>

class RangeSensor {
 public:
  enum class Poll : uint8_t { None, Reading, Error };

  bool begin();  // after the OLED has started Wire; false when no VL53L0X answers
  Poll poll(uint32_t now, uint16_t& rawMm);
  bool present() const { return ok_; }

 private:
  bool ok_ = false;
  uint32_t lastPoll_ = 0;
};
