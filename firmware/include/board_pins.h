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

// ---------------------------------------------------------------- distance sensor (used since 0.7.0)
// VL53L0X at 0x29 on the I2C bus above. XSHUT (GPIO14) is NOT driven: the breakout keeps it on.

// ---------------------------------------------------------------- motors and servo (assigned 2026-11-29)
// Approved by the owner. NOT powered in the current USB-powered setup, and NEVER driven HIGH by any
// firmware in this repository yet (motor outputs are simulated). Every firmware calls
// boardSafeOutputs() (board_safety.h) first thing in setup(): all five pins are driven LOW
// (DRV8833 inputs LOW = coast, servo signal LOW = no pulses).
//
// Verified constraints (ESP32-S3 datasheet, N16R8):
//   * GPIO39-42 are the pad-JTAG pins (MTCK/MTDO/MTDI/MTMS). JTAG debugging on this board uses
//     the built-in USB-JTAG (GPIO19/20), so they are ordinary GPIOs; an external JTAG probe can
//     no longer be used. They are not strapping pins and not used by flash/PSRAM.
//   * !! GPIO39 (MTCK) has an internal weak PULL-UP from chip reset until the firmware sets it
//     (also while flashing), unless eFuse DIS_PAD_JTAG is burnt. On a DRV8833 input that reads
//     HIGH -> motor A could run during boot/flashing. REQUIRED when motors are wired: a 4.7 kOhm
//     pull-down from GPIO39 to GND (10 kOhm on GPIO40-42 and GPIO21 recommended), and the motor
//     power switch OFF while flashing. GPIO40-42 and GPIO21 float at reset (input only).
//   * None of them is an FSPI pin: GPIO10-13 stay free for the SPI bus (MicroSD now, the 3.5"
//     ILI9488 TFT later), which keeps the fast IO-MUX SPI path for the display.
#define PIN_MOTOR_IN1 39  // DRV8833 AIN1 - left motor  (needs the 4.7 kOhm pull-down, see above)
#define PIN_MOTOR_IN2 40  // DRV8833 AIN2 - left motor
#define PIN_MOTOR_IN3 41  // DRV8833 BIN1 - right motor
#define PIN_MOTOR_IN4 42  // DRV8833 BIN2 - right motor
#define PIN_SERVO 21      // MG90S signal (LEDC 50 Hz later). Servo power from a separate 5 V supply.
// Older names (Phase 1 documents)
#define PIN_MOTOR_AIN1 PIN_MOTOR_IN1
#define PIN_MOTOR_AIN2 PIN_MOTOR_IN2
#define PIN_MOTOR_BIN1 PIN_MOTOR_IN3
#define PIN_MOTOR_BIN2 PIN_MOTOR_IN4

// ---------------------------------------------------------------- planned, not used yet
// MicroSD (SPI, ESP32-S3 FSPI default pins); the 3.5" ILI9488 TFT will share this bus later.
#define PIN_SD_CS 10
#define PIN_SD_MOSI 11
#define PIN_SD_SCK 12
#define PIN_SD_MISO 13
// VL53L0X shutdown line (not driven: the breakout keeps the sensor on)
#define PIN_TOF_XSHUT 14
// AI-Thinker ESP32-CAM: separate MCU, NOT implemented yet (docs/CAMERA_PLAN.md).
// Planned: UART1 link, S3 GPIO1 (TX) -> CAM GPIO13, CAM GPIO14 -> S3 GPIO2 (RX); CAM has no Wi-Fi.
#define PIN_CAM_UART_TX 1
#define PIN_CAM_UART_RX 2
