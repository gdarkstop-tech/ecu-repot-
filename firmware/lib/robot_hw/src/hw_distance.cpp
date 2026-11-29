#include "hw_distance.h"

#include <Arduino.h>
#include <VL53L0X.h>
#include <Wire.h>

namespace {
constexpr uint8_t kAddr = 0x29;
constexpr uint8_t kModelIdReg = 0xC0;  // reads 0xEE on a VL53L0X
constexpr uint32_t kPollEveryMs = 10;  // a register read costs ~0.1 ms at 400 kHz
VL53L0X g_dev;
}  // namespace

bool RangeSensor::begin() {
  ok_ = false;
  Wire.beginTransmission(kAddr);
  if (Wire.endTransmission() != 0) return false;  // nothing at 0x29
  g_dev.setBus(&Wire);  // default address 0x29; nothing is written before the model check
  if (g_dev.readReg(kModelIdReg) != 0xEE) return false;  // something else lives at 0x29
  g_dev.setTimeout(30);
  if (!g_dev.init()) return false;
  g_dev.setMeasurementTimingBudget(33000);
  g_dev.startContinuous(0);  // back-to-back measurements
  ok_ = true;
  return true;
}

RangeSensor::Poll RangeSensor::poll(uint32_t now, uint16_t& rawMm) {
  if (!ok_ || now - lastPoll_ < kPollEveryMs) return Poll::None;
  lastPoll_ = now;
  uint8_t st = g_dev.readReg(VL53L0X::RESULT_INTERRUPT_STATUS);
  if (g_dev.last_status != 0) return Poll::Error;
  if ((st & 0x07) == 0) return Poll::None;  // no new measurement yet
  // Same registers as the library's readRangeContinuousMillimeters(), without its busy-wait.
  rawMm = g_dev.readReg16Bit(VL53L0X::RESULT_RANGE_STATUS + 10);
  g_dev.writeReg(VL53L0X::SYSTEM_INTERRUPT_CLEAR, 0x01);
  return g_dev.last_status != 0 ? Poll::Error : Poll::Reading;
}
