// Safe state for every actuator pin + compile-time checks of the pin map (board_pins.h).
//
// boardSafeOutputs() must be the FIRST call in setup() of every firmware: it drives the DRV8833
// inputs and the servo signal LOW. Until motors are wired and a reviewed motor build exists,
// nothing in this repository ever drives these pins HIGH.
#pragma once
#include "board_pins.h"

namespace board_check {

constexpr int kPins[] = {PIN_I2C_SDA,   PIN_I2C_SCL,   PIN_MUTE_BUTTON, PIN_MIC_SCK,   PIN_MIC_WS,
                         PIN_MIC_SD,    PIN_AMP_BCLK,  PIN_AMP_LRC,     PIN_AMP_DIN,   PIN_AMP_SD,
                         PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_IN3,   PIN_MOTOR_IN4, PIN_SERVO,
                         PIN_SD_CS,     PIN_SD_MOSI,   PIN_SD_SCK,      PIN_SD_MISO,   PIN_TOF_XSHUT,
                         PIN_CAM_UART_TX, PIN_CAM_UART_RX};
constexpr int kCount = sizeof(kPins) / sizeof(kPins[0]);

constexpr bool unique() {
  for (int i = 0; i < kCount; i++)
    for (int j = i + 1; j < kCount; j++)
      if (kPins[i] == kPins[j]) return false;
  return true;
}
// Flash (26-32), octal PSRAM (33-37), native USB (19/20), UART0 (43/44), strapping (0/3/45/46),
// and pins that do not exist on the ESP32-S3 (22-25).
constexpr bool reserved(int p) {
  return (p >= 22 && p <= 37) || p == 19 || p == 20 || p == 43 || p == 44 || p == 0 || p == 3 || p == 45 ||
         p == 46 || p < 0 || p > 48;
}
constexpr bool noneReserved() {
  for (int i = 0; i < kCount; i++)
    if (reserved(kPins[i])) return false;
  return true;
}
// Actuators must stay off the FSPI IO-MUX pins (9-14), kept for the SPI display / SD card.
constexpr bool offSpi(int p) { return p < 9 || p > 14; }

static_assert(unique(), "board_pins.h: two functions share one GPIO");
static_assert(noneReserved(), "board_pins.h: a pin is reserved on the ESP32-S3 N16R8");
static_assert(offSpi(PIN_MOTOR_IN1) && offSpi(PIN_MOTOR_IN2) && offSpi(PIN_MOTOR_IN3) && offSpi(PIN_MOTOR_IN4) &&
                  offSpi(PIN_SERVO),
              "board_pins.h: actuators must not take the FSPI pins reserved for the TFT / SD card");

}  // namespace board_check

#ifdef ARDUINO
#include <Arduino.h>
inline void boardSafeOutputs() {
  static const uint8_t kActuators[] = {PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_IN3, PIN_MOTOR_IN4, PIN_SERVO};
  for (uint8_t p : kActuators) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
}
#endif
