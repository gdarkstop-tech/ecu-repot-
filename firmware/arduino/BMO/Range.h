#pragma once
// VL53L0X front distance sensor: SDA 8, SCL 9. Front only. Nothing in range = clear (keep
// driving); closer than 20 cm = blocked (forward stops); broken or stale = invalid (disarmed).
#include "BmoLogic.h"

static const uint32_t RANGE_STALE_MS = 250;
static Adafruit_VL53L0X rangeSensor;
static bool rangeReady = false, rangeValid = false, rangeBlocked = true;
static bool rangePaused = false, discardRange = false, rangeNothing = false;
static uint16_t rangeMM = 0;
static uint8_t rangeStatus = 255;
static uint32_t rangeAt = 0, rangePollAt = 0, rangeResumedAt = 0;

static bool rangeFresh() { return rangeReady && rangeValid && millis() - rangeAt <= RANGE_STALE_MS; }
// Just after a microphone/speaker pause the sensor needs a moment: stop, but do not disarm.
static bool rangeRecovering() { return rangePaused || discardRange || millis() - rangeResumedAt < 400; }

static void rangeReport() {
  if (!rangeReady) Serial.println("DISTANCE NOT READY: check SDA 8, SCL 9, 3.3V, GND");
  else if (!rangeFresh()) Serial.printf("DISTANCE INVALID/STALE | status=%u | driving locked\n", (unsigned)rangeStatus);
  else if (rangeNothing) Serial.println("DISTANCE: nothing in front within range | CLEAR");
  else Serial.printf("DISTANCE %u mm status=%u | %s\n", (unsigned)rangeMM, (unsigned)rangeStatus,
                     rangeBlocked ? "BLOCKED: forward stopped, reverse allowed" : "CLEAR");
}

static bool initRange() {
  if (!Wire.begin(8, 9, 100000)) return false;
  Wire.setTimeOut(25);
  return rangeSensor.begin(0x29, false, &Wire) && rangeSensor.startRangeContinuous(60);
}

// Paused while the microphone or speaker runs; the first reading after a pause is discarded.
static void updateRange(bool pause) {
  if (pause) {
    rangePaused = true;
    rangeValid = false;
    rangeBlocked = true;
    return;
  }
  if (rangePaused) {
    rangePaused = false;
    discardRange = true;
    rangeResumedAt = millis();
  }
  if (!rangeReady) return;
  if (millis() - rangePollAt >= 10) {
    rangePollAt = millis();
    if (rangeSensor.isRangeComplete()) {
      rangeMM = rangeSensor.Status == VL53L0X_ERROR_NONE ? rangeSensor.readRangeResult() : 0xffff;
      rangeStatus = rangeSensor.Status == VL53L0X_ERROR_NONE ? rangeSensor.readRangeStatus() : 255;  // after the read
      if (discardRange) {
        discardRange = false;
        return;
      }
      bmo::RangeVerdict v = bmo::classifyRange(rangeStatus, rangeMM, rangeBlocked);
      rangeAt = millis();
      rangeValid = v != bmo::RangeVerdict::Invalid;
      rangeBlocked = v != bmo::RangeVerdict::Clear;
      rangeNothing = v == bmo::RangeVerdict::Clear && rangeStatus == 4;
    }
  }
  if (millis() - rangeAt > RANGE_STALE_MS) {
    rangeValid = false;
    rangeBlocked = true;
  }
}
