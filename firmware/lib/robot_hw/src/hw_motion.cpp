#include "hw_motion.h"

#include <Arduino.h>
#include <VL53L0X.h>
#include <Wire.h>
#include <esp_timer.h>

#include "board_pins.h"

namespace robot {

namespace {
constexpr uint8_t kChAIn1 = 0, kChAIn2 = 1;  // left wheel  (DRV8833 channel A)
constexpr uint8_t kChBIn1 = 2, kChBIn2 = 3;  // right wheel (DRV8833 channel B)
constexpr uint8_t kChServo = 4;
constexpr uint32_t kMotorHz = 20000;
constexpr uint8_t kMotorBits = 10;
constexpr uint32_t kMotorMax = (1u << kMotorBits) - 1;  // core 2.x writes this as 100 %
constexpr uint32_t kServoHz = 50;
constexpr uint8_t kServoBits = 14;
constexpr uint32_t kServoPeriodUs = 1000000 / kServoHz;
constexpr uint8_t kTofAddr = 0x29;

const uint8_t kMotorPins[] = {PIN_MOTOR_AIN1, PIN_MOTOR_AIN2, PIN_MOTOR_BIN1, PIN_MOTOR_BIN2};

VL53L0X g_tof;

inline uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }
}  // namespace

// ------------------------------------------------------------------ wheels + servo
void MotorOutput::beginEarly() {
  for (uint8_t p : kMotorPins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  pinMode(PIN_SERVO, OUTPUT);
  digitalWrite(PIN_SERVO, LOW);
}

void MotorOutput::begin() {
  if (started_) return;
  ledcSetup(kChAIn1, kMotorHz, kMotorBits);
  ledcSetup(kChAIn2, kMotorHz, kMotorBits);
  ledcSetup(kChBIn1, kMotorHz, kMotorBits);
  ledcSetup(kChBIn2, kMotorHz, kMotorBits);
  ledcSetup(kChServo, kServoHz, kServoBits);
  for (uint8_t ch = 0; ch < 4; ch++) {
    ledcWrite(ch, 0);
    ledcAttachPin(kMotorPins[ch], ch);
  }
  ledcWrite(kChServo, 0);
  ledcAttachPin(PIN_SERVO, kChServo);
  lastApplyMs_ = nowMs();
  started_ = true;

  esp_timer_create_args_t args = {};
  args.callback = &MotorOutput::watchdogCb;
  args.arg = this;
  args.dispatch_method = ESP_TIMER_TASK;
  args.name = "motion_wd";
  esp_timer_handle_t h = nullptr;
  if (esp_timer_create(&args, &h) == ESP_OK && esp_timer_start_periodic(h, 50 * 1000) == ESP_OK) timer_ = h;
}

void MotorOutput::watchdogCb(void* arg) {
  MotorOutput* self = static_cast<MotorOutput*>(arg);
  if (!self->started_ || self->tripped_ || !self->driving_) return;
  if ((uint32_t)(nowMs() - self->lastApplyMs_) > kWatchdogMs) {
    self->cutAll();
    self->driving_ = false;
    self->tripped_ = true;
    self->trips_ = self->trips_ + 1;
  }
}

bool MotorOutput::takeTrip() {
  if (!tripped_) return false;
  tripped_ = false;
  lastApplyMs_ = nowMs();
  return true;
}

void MotorOutput::cutAll() {
  if (!started_) {
    beginEarly();
    return;
  }
  for (uint8_t ch = 0; ch < 4; ch++) ledcWrite(ch, 0);
  ledcWrite(kChServo, 0);
  driving_ = false;
}

// DRV8833 "slow decay": one input held high, the other PWM'd; low time on the PWM'd input
// drives, high time brakes. Gives usable torque at low duty, where TT motors otherwise stall.
void MotorOutput::writeWheel(uint8_t chA, uint8_t chB, int8_t pct, bool brake) {
  if (brake) {
    ledcWrite(chA, kMotorMax);
    ledcWrite(chB, kMotorMax);
    return;
  }
  if (pct == 0) {
    ledcWrite(chA, 0);
    ledcWrite(chB, 0);
    return;
  }
  int p = pct < 0 ? -pct : pct;
  if (p > 100) p = 100;
  uint32_t pwm = (uint32_t)((100 - p) * kMotorMax / 100);
  if (pct > 0) {
    ledcWrite(chA, kMotorMax);
    ledcWrite(chB, pwm);
  } else {
    ledcWrite(chA, pwm);
    ledcWrite(chB, kMotorMax);
  }
}

void MotorOutput::apply(const WheelOutput& w, uint16_t servoPulseUs) {
  if (!started_) return;
  lastApplyMs_ = nowMs();
  if (tripped_) return;  // stays cut until the loop has acknowledged it (takeTrip)
  writeWheel(kChAIn1, kChAIn2, w.left, w.brake);
  writeWheel(kChBIn1, kChBIn2, w.right, w.brake);
  uint32_t duty = 0;
  if (servoPulseUs >= 400 && servoPulseUs <= 2600)
    duty = (uint32_t)servoPulseUs * (1u << kServoBits) / kServoPeriodUs;
  ledcWrite(kChServo, duty);
  driving_ = w.brake || w.left || w.right || duty;
}

// ------------------------------------------------------------------ VL53L0X
bool DistanceSensor::begin() {
  Wire.beginTransmission(kTofAddr);
  if (Wire.endTransmission() != 0) return present_ = false;
  g_tof.setBus(&Wire);
  g_tof.setTimeout(50);
  if (!g_tof.init()) return present_ = false;
  g_tof.setMeasurementTimingBudget(33000);  // ~30 readings/s
  g_tof.startContinuous(0);                 // back-to-back
  return present_ = true;
}

bool DistanceSensor::poll(int& mm) {
  if (!present_) return false;
  // Data ready? (bits 0-2 of the interrupt status). Avoids the library's blocking wait.
  if ((g_tof.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) == 0) return false;
  uint16_t r = g_tof.readRangeContinuousMillimeters();
  if (g_tof.timeoutOccurred()) {
    errors_++;
    return false;
  }
  // 8190/8191 = no target in range: nothing ahead within the sensor's reach.
  mm = r >= 8000 ? 2000 : (int)r;
  last_ = mm;
  return true;
}

}  // namespace robot
