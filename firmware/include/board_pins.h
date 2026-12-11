// Educational robot — GPIO assignments for ESP32-S3-DevKitC-1 N16R8.
//
// Single source of truth for pin usage. docs/WIRING.md mirrors this file.
//
// Pins that MUST NOT be used on an N16R8 board:
//   GPIO26-32  internal SPI flash
//   GPIO33-37  internal octal PSRAM (the "R8" in N16R8)
//   GPIO19/20  native USB D-/D+ (USB-Serial/JTAG)
//   GPIO43/44  UART0 TX/RX (USB-UART bridge port, boot log)
//   GPIO0/3/45/46 strapping pins (boot mode / JTAG / flash voltage)
//   GPIO38/48  on-board RGB LED (v1.1 uses 38, v1.0 uses 48) — left free
#pragma once

// ---------------------------------------------------------------- display bus
// SH1106 1.3" OLED (I2C 0x3C, sometimes 0x3D). VL53L0X (0x29) will share this bus.
#define PIN_I2C_SDA 8
#define PIN_I2C_SCL 9
#define I2C_BUS_HZ 400000

// ---------------------------------------------------------------- user input
// PBS-33B momentary push button between GPIO4 and GND (internal pull-up).
// Short press toggles software microphone mute.
#define PIN_MUTE_BUTTON 4

// ---------------------------------------------------------------- audio in
// INMP441 I2S MEMS microphone on I2S0 (RX). L/R pin tied to GND = left channel.
#define PIN_MIC_SCK 5   // INMP441 SCK  (bit clock)
#define PIN_MIC_WS 6    // INMP441 WS   (word select / LRCLK)
#define PIN_MIC_SD 7    // INMP441 SD   (data out of the mic)

// ---------------------------------------------------------------- audio out
// MAX98357A I2S class-D amplifier on I2S1 (TX), 4 ohm 3 W speaker.
#define PIN_AMP_BCLK 15
#define PIN_AMP_LRC 16
#define PIN_AMP_DIN 17
#define PIN_AMP_SD 18   // amplifier enable: HIGH = on (left channel), LOW = shutdown

// ---------------------------------------------------------------- movement (docs/MOTION.md)
// Implemented in firmware 0.7.0; NOT yet verified on hardware. Off until `motion on` / `servo on`.
// DRV8833 dual H-bridge, two TT gear motors. A = left wheel, B = right wheel.
// GPIO39-42 float at reset (no internal pulls, ESP32-S3 datasheet) and the DRV8833 has
// internal pull-downs, so the motors coast while the chip boots. Optional extra safety:
// 10 kOhm from each IN pin to GND. Motor power (VM) comes from the 4xAA pack, never a GPIO.
#define PIN_MOTOR_AIN1 39
#define PIN_MOTOR_AIN2 40
#define PIN_MOTOR_BIN1 41
#define PIN_MOTOR_BIN2 42
// One MG90S servo (LEDC 50 Hz). Signal only from the ESP32; power from the 4xAA pack.
#define PIN_SERVO 21
// VL53L0X distance sensor: on the I2C bus above (0x29), optional, detected at boot.
// Its XSHUT pin is left to the module's own pull-up (only needed for several sensors).

// ---------------------------------------------------------------- planned, not used yet
// MicroSD (SPI, ESP32-S3 FSPI default pins) — will be re-planned with the TFT (shared SPI)
#define PIN_SD_CS 10
#define PIN_SD_MOSI 11
#define PIN_SD_SCK 12
#define PIN_SD_MISO 13
// AI-Thinker ESP32-CAM: separate MCU, NOT implemented yet (docs/CAMERA_PLAN.md).
// Planned: UART1 link, S3 GPIO1 (TX) -> CAM GPIO13, CAM GPIO14 -> S3 GPIO2 (RX); CAM has no Wi-Fi.
#define PIN_CAM_UART_TX 1
#define PIN_CAM_UART_RX 2
