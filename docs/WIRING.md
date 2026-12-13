# Wiring — ESP32-S3-DevKitC-1 N16R8

Source of truth for pins: [`firmware/include/board_pins.h`](../firmware/include/board_pins.h).
**Only the OLED and the mute button are needed for phase 1.** Everything else is optional until
its phase.

> Power off (unplug USB) before changing wiring. All signal lines are **3.3 V**. Never connect a
> 5 V signal to a GPIO.

## Phase 1 — OLED (required)

| SH1106 1.3" OLED pin | ESP32-S3 pin | Notes |
|---|---|---|
| VCC | **3V3** | Not 5 V |
| GND | GND | |
| SDA | **GPIO8** | I2C data |
| SCL | **GPIO9** | I2C clock |

The module's own pull-up resistors are used (most modules have 4.7–10 kΩ). Address is usually
`0x3C` (sometimes `0x3D`, selected by a jumper/resistor on the back). The firmware tries both.

## Mute button (PBS-33B)

| Button pin | ESP32-S3 pin |
|---|---|
| one leg | **GPIO4** |
| other leg | GND |

Internal pull-up is enabled, so no resistor is needed. **Short press** = mute/unmute the
microphone. **Long press (1.2 s)** = next activity in offline mode. If the button is not
connected the pin reads "not pressed", which is safe.

## Phase 2 — Microphone: INMP441 (I2S0, input)

| INMP441 pin | ESP32-S3 pin | Notes |
|---|---|---|
| VDD | 3V3 | |
| GND | GND | |
| SCK | **GPIO5** | bit clock |
| WS | **GPIO6** | word select |
| SD | **GPIO7** | data from the mic |
| L/R | **GND** | selects the LEFT channel |

If `mic_test` reports `all_zero`, re-check the wiring; if the wiring is right, send
`set mic_channel right` in the console and reboot (some modules/boards swap channels).

## Phase 2 — Speaker: MAX98357A (I2S1, output) + 4 Ω 3 W speaker

| MAX98357A pin | ESP32-S3 pin | Notes |
|---|---|---|
| VIN | **5V** (VBUS) | The amp needs 5 V for full volume; logic stays 3.3 V-compatible |
| GND | GND | |
| BCLK | **GPIO15** | |
| LRC | **GPIO16** | |
| DIN | **GPIO17** | |
| SD | **GPIO18** | **Required** (without it the amp stays silent). Every firmware drives it LOW first thing at boot; the speaker driver sets it HIGH only after the I2S clock runs and silence is queued, and LOW again after a fade-out (no start-up buzz). Settle time: `set amp_settle <ms>` (default 40) |
| GAIN | leave unconnected | 9 dB default; tie to GND for 12 dB if too quiet |
| Speaker + / − | speaker terminals | 4 Ω, 3 W |

Keep the speaker facing away from the microphone and at least ~10 cm from it. This works
together with the firmware's echo guard (the mic is switched off while the robot speaks).

## Power (standalone operation)

- Power the DevKitC from the JOYROOM JR-PBF12 power bank through the board's USB-C port.
- A speaker at loud volume draws peaks around 0.6–0.8 A at 5 V; Wi-Fi adds ~0.3 A peaks. Use a
  good USB-C cable. If the robot resets when it starts talking (brown-out), lower `volume` or
  add a 470–1000 µF capacitor across the MAX98357A VIN/GND.
- Some power banks switch off when the current draw is very low. If the robot powers down while
  idle, check the power bank's "low-current mode" (often a double-press of its button).

## VL53L0X distance sensor (used since firmware 0.7.0)

| VL53L0X pin | ESP32-S3 pin | Notes |
|---|---|---|
| VIN | 3V3 (or 5V if your breakout has a regulator and says so) | |
| GND | GND | |
| SDA | **GPIO8** | shared with the OLED |
| SCL | **GPIO9** | shared with the OLED |
| XSHUT | leave unconnected | the breakout's pull-up keeps the sensor on (GPIO14 is reserved, not driven) |
| GPIO1 / INT | leave unconnected | the firmware polls the result register |

Checks: the diag firmware reports `"stage":"tof","vl53l0x":true` (model id 0xEE); the robot
firmware's `distance` console command shows `clear` / `obstacle` (below 15 cm, clear again above 18 cm).

## 3.5" ILI9488 TFT, 480 × 320 SPI (assigned 2026-12-01 — test it with `tft_diag`, docs/TFT_TEST.md)

| TFT module pin | ESP32-S3 pin | Notes |
|---|---|---|
| VCC | **LM2596 OUT+ (~4.7–5 V)** | Tested 2026-12-13: the screen does **not** start on the ESP32's 3V3. This module has its own 3.3 V regulator and needs ~5 V. Add 100–470 µF across VCC–GND at the screen against LM2596 noise |
| GND | GND | Short, direct wire to an ESP32 GND pin; the LM2596 OUT− goes to the same GND |
| CS | **GPIO47** | 3.3 V on the N16R8; on an "N16R8**V**" (1.8 V flash) module GPIO47 would be 1.8 V |
| RESET | **GPIO1** | (was the planned camera UART; the camera will use Wi-Fi) |
| DC / RS | **GPIO2** | |
| SDI / MOSI | **GPIO11** | FSPI IO-MUX pin: fastest SPI path |
| SCK | **GPIO12** | FSPI IO-MUX pin |
| LED (backlight) | **3V3** | always on |
| SDO / MISO | **not connected** | the display is write-only; GPIO13 stays for the MicroSD card |
| T_* (touch) | not connected | no touch on this module |

The OLED, microphone, amplifier, VL53L0X, button, motor and servo pins do not change.

## Planned (not used by the current firmware)

Nothing here is driven by the firmware: motor outputs are **simulated** until an external motor
supply is fitted and checked. **Never power the TT motors or the servo from the ESP32 board while
it runs from the laptop's USB.** Pin choice for motors/servo is still open — see
[BMO_EXPANSION_PLAN.md §2](BMO_EXPANSION_PLAN.md#2-gpio-audit-nothing-was-silently-changed)
(the proposed GPIO10-13 would collide with the SPI bus for the TFT/SD card).

| Module | Pins | Notes |
|---|---|---|
| MicroSD (SPI) | CS 10, MOSI 11, SCK 12, MISO 13 | Shares MOSI/SCK with the TFT; own chip select |
| MG90S servo | **GPIO21** (assigned) | Power from a separate 5 V supply, **not** the board; common GND; 10 kΩ pull-down recommended (GPIO21 floats at reset) |
| DRV8833 motors | **IN1 39, IN2 40 (left), IN3 41, IN4 42 (right)** — assigned 2026-11-29 | **Required: 4.7 kΩ pull-down GPIO39→GND** (GPIO39 is the JTAG MTCK pin and has an internal pull-up from reset until the firmware runs — and while flashing — which would read HIGH on the DRV8833). 10 kΩ pull-downs on 40-42 recommended. Separate motor battery, common GND, ≥ 470 µF at VM, physical motor switch OFF while flashing |
| AI-Thinker ESP32-CAM | Wi-Fi only (no wires to the S3) | It is a separate computer with its own firmware; GPIO1/2 now belong to the TFT |

## Pins you must not use on an N16R8

GPIO26–32 (flash), GPIO33–37 (octal PSRAM), GPIO19/20 (native USB), GPIO43/44 (UART0),
GPIO0/3/45/46 (strapping), GPIO38/48 (on-board RGB LED).
