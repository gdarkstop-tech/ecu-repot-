// Wheels (DRV8833), servo (MG90S) and distance sensor (VL53L0X) hardware.
//
// The decisions (what may move, how fast, for how long) are made by robot_logic/motion.h and
// unit-tested on the host; this layer only turns them into pin signals, plus one safety net
// that does not trust the main loop:
//
//   Watchdog. A periodic esp_timer (it runs in the esp_timer task, not in loop()) cuts the
//   motor and servo outputs if apply() has not been called for kWatchdogMs. A main loop that
//   hangs, or code that forgets to tick the controllers, therefore cannot leave a wheel
//   turning. It does not depend on Wi-Fi or the gateway.
//
//   Boot. GPIO39-42 have no internal pull-up/down at reset (ESP32-S3 datasheet, pin overview)
//   and the DRV8833 has internal pull-downs on its inputs, so the motors coast while the chip
//   boots. beginEarly() drives the pins LOW as the very first thing in setup(); the PWM is
//   attached only when wheels are enabled. The servo pin stays LOW (no pulses) until the
//   servo is enabled and its start delay has passed.
//
// LEDC (Arduino core 2.x pairs channels per timer: 0/1, 2/3, 4/5, 6/7):
//   channels 0-3  motor inputs, 20 kHz (inaudible), 10 bit
//   channel  4    servo, 50 Hz, 14 bit   (channel 5 must stay unused or also run at 50 Hz)
//   channels 6/7  free (TFT backlight uses 6)
#pragma once
#include <stdint.h>

#include "motion.h"

namespace robot {

class MotorOutput {
 public:
  static constexpr uint32_t kWatchdogMs = 300;

  // Pins LOW at once (both DRV8833 inputs low = coast). Call first thing in setup().
  static void beginEarly();
  void begin();                       // attaches PWM and starts the watchdog (idempotent)
  bool started() const { return started_; }
  void apply(const WheelOutput& w, uint16_t servoPulseUs);  // call every loop
  void cutAll();                      // coast + no servo pulse, at once
  // True once after the watchdog cut the outputs: the caller must stop the controllers
  // (so a stalled move does not resume) before outputs are driven again.
  bool takeTrip();
  uint32_t watchdogTrips() const { return trips_; }

 private:
  static void watchdogCb(void* arg);
  void writeWheel(uint8_t chA, uint8_t chB, int8_t pct, bool brake);

  bool started_ = false;
  volatile uint32_t lastApplyMs_ = 0;
  volatile bool tripped_ = false;
  volatile bool driving_ = false;  // any output non-zero: only then can the watchdog trip
  volatile uint32_t trips_ = 0;
  void* timer_ = nullptr;
};

// VL53L0X on the shared I2C bus (address 0x29). Optional: absent = distance unknown.
class DistanceSensor {
 public:
  bool begin();             // probes the bus; false when there is no sensor
  bool present() const { return present_; }
  // Non-blocking: returns true with a new reading in mm (>= 2000 means "nothing in range").
  bool poll(int& mm);
  int last() const { return last_; }
  uint32_t errors() const { return errors_; }

 private:
  bool present_ = false;
  int last_ = -1;
  uint32_t errors_ = 0;
};

}  // namespace robot
