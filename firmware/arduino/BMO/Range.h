#pragma once
// VL53L0X front distance sensor: SDA 8, SCL 9 (unchanged). Front only: it cannot see behind
// or beside the robot. Nothing within range = clear (keep driving); closer than 20 cm = blocked
// (forward stops at once); a broken, missing or stale sensor = invalid (driving disarmed).
#include "BmoLogic.h"

static const uint16_t RANGE_STOP_MM = 200, RANGE_RELEASE_MM = 220;
static const uint32_t RANGE_STALE_MS = 250;

static Adafruit_VL53L0X rangeSensor;
static bool rangeReady = false, rangeValid = false, rangeBlocked = true;
static bool rangePaused = false, discardRange = false, rangeNothing = false;
static uint32_t rangeResumedAt = 0;
static uint16_t rangeMM = 0;
static uint8_t rangeStatus = 255;
static uint32_t rangeAt = 0, rangePollAt = 0;

// A recent, usable reading exists (the sensor works right now; "nothing in range" counts).
static bool rangeFresh() { return rangeReady && rangeValid && millis() - rangeAt <= RANGE_STALE_MS; }

static void rangeReport() {
  if (!rangeReady) Serial.println("DISTANCE NOT READY: check SDA 8, SCL 9, 3.3V, GND");
  else if (!rangeFresh())
    Serial.printf("DISTANCE INVALID/STALE | status=%u | driving locked\n", (unsigned)rangeStatus);
  else if (rangeNothing)
    Serial.println("DISTANCE: nothing in front within range | CLEAR");
  else
    Serial.printf("DISTANCE %u mm (%.1f cm) status=%u | %s\n", (unsigned)rangeMM, rangeMM / 10.0,
                  (unsigned)rangeStatus, rangeBlocked ? "BLOCKED: forward stopped, reverse allowed" : "CLEAR");
}

// Just after the microphone/speaker pause the sensor needs a moment: stop, but do not disarm.
static bool rangeRecovering() { return rangePaused || discardRange || millis() - rangeResumedAt < 400; }

static bool initRange() {
  if (!Wire.begin(8, 9, 100000)) return false;
  Wire.setTimeOut(25);
  if (!rangeSensor.begin(0x29, false, &Wire)) return false;
  return rangeSensor.startRangeContinuous(60);
}

// Paused while the microphone or speaker runs (keeps the I2S streams fed); the first reading
// after a pause is discarded.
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
  uint32_t now = millis();
  if (now - rangePollAt >= 10) {
    rangePollAt = now;
    if (rangeSensor.isRangeComplete()) {
      uint16_t mm = 0xffff;
      if (rangeSensor.Status == VL53L0X_ERROR_NONE) mm = rangeSensor.readRangeResult();
      rangeStatus = rangeSensor.Status == VL53L0X_ERROR_NONE ? rangeSensor.readRangeStatus() : 255;
      rangeMM = mm;
      if (discardRange) {  // first reading after a pause: ignore it
        discardRange = false;
        return;
      }
      bmo::RangeVerdict v = bmo::classifyRange(rangeStatus, mm, rangeBlocked, RANGE_STOP_MM, RANGE_RELEASE_MM);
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
