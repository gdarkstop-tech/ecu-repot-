# Wiring: BMO robot (ESP32-S3 N16R8, firmware V19)

The pins below are exactly the ones in `firmware/arduino/BMO` (V19; unchanged from V18).
The pictures are in `docs/images/wiring/`.

> Unplug USB and the battery output before changing any wire. All signals are **3.3 V**:
> never connect a 5 V wire to a GPIO.

![Overview](images/wiring/bmo-overview.png)

## Power

![Power](images/wiring/bmo-power.png)

- **Power bank** → ESP32-S3 by USB-C, and → ESP32-CAM (on its MB board) by Micro-USB.
- **2S Li-ion 7.4 V + BMS** → **LM2596** (output set to **5.1 V**) → breadboard **+ rail**.
- The + rail feeds: screen **VCC**, amplifier **VIN**, motor driver **VM**.
- **1000 µF 16 V** capacitor across the + and − rails (its + leg on the + rail).
- **One ground**: LM2596 OUT− → − rail → a wire to an ESP32-S3 **GND** pin. All module GNDs on
  the same ground.
- The ESP32-S3 **3V3** pin feeds: screen **LED**, microphone **VDD**, distance laser **VIN**.
- **Never** connect the LM2596 + output to the ESP32-S3 **5V** pin while it is on USB.

## Module by module

![Modules](images/wiring/bmo-modules.png)

### 3.5" ILI9488 SPI screen

| Screen pin | Goes to | Notes |
|---|---|---|
| VCC | LM2596 + rail (5.1 V) | does **not** start on 3.3 V (tested 2026-12-13) |
| GND | GND | short, direct wire |
| CS | **GPIO47** | |
| RESET | **GPIO1** | |
| DC / RS | **GPIO2** | |
| SDI (MOSI) | **GPIO11** | |
| SCK | **GPIO12** | keep away from the other wires |
| LED | 3V3 | backlight always on |
| SDO (MISO) | not connected | write-only screen |
| T_* (touch) | not connected | |

The screen runs at 1 MHz because long wires corrupt it (docs/TFT_TEST.md). Keep its wires under
~10 cm. `SPI 2`, `SPI 4`... in the Serial Monitor test faster speeds.

### INMP441 microphone (I2S)

| Mic pin | Goes to |
|---|---|
| VDD | 3V3 |
| GND | GND |
| SCK | **GPIO5** |
| WS | **GPIO6** |
| SD | **GPIO7** |
| L/R | GND (left channel) |

### MAX98357A amplifier (I2S) + 4 Ω speaker

| Amp pin | Goes to | Notes |
|---|---|---|
| VIN | LM2596 + rail (5.1 V) | |
| GND | GND | |
| BCLK | **GPIO15** | |
| LRC | **GPIO16** | |
| DIN | **GPIO17** | |
| SD | **GPIO18** | required: the firmware turns the amplifier on only while BMO speaks |
| GAIN | not connected | 9 dB |
| SPK+ / SPK− | speaker only | never to GND or a rail |

Keep the speaker facing away from the microphone.

### VL53L0X distance laser (I2C)

| Sensor pin | Goes to | Notes |
|---|---|---|
| VIN | 3V3 | |
| GND | GND | |
| SDA | **GPIO8** | |
| SCL | **GPIO9** | |
| XSHUT | not connected | |
| GPIO1 (INT) | not connected | |

Faces forward. Driving: nothing in range → keeps going; closer than 20 cm → forward stops at once
(reverse still allowed); sensor not working → stop and disarm.

### Buttons (to GND, internal pull-ups)

| Button | One leg | Other leg |
|---|---|---|
| Mute | **GPIO4** | GND |
| Talk | **GPIO13** | GND |
| Stop | **GPIO14** | GND |

No resistors needed. The motor task reads Stop directly, so it stops the wheels even if the rest
of the program is busy.

### DRV8833 motor driver + two TT motors

| Driver pin | Goes to | Notes |
|---|---|---|
| VM (VCC) | LM2596 + rail (5.1 V) | |
| GND | GND | |
| IN1 | **GPIO39** | left wheel |
| IN2 | **GPIO40** | left wheel |
| IN3 | **GPIO41** | right wheel |
| IN4 | **GPIO42** | right wheel |
| OUT1 / OUT2 | left TT motor | |
| OUT3 / OUT4 | right TT motor | if a wheel turns backwards: `FLIPA` / `FLIPB` |

Recommended: a **4.7 kΩ resistor from GPIO39 to GND**. GPIO39 is pulled high inside the chip
during reset and flashing, so without it the left wheel can twitch then. First drive tests with
the wheels in the air.

### ESP32-CAM (AI Thinker)

Powered from the power bank's Micro-USB through its MB board. **No wires to the ESP32-S3**: it is a
separate computer (sketch `firmware/arduino/BMO_Camera`) that talks to BMO over Wi-Fi.

## Where the pins are on the board

![Board pinout](images/wiring/bmo-board-pinout.png)

Pin order of the Espressif ESP32-S3-DevKitC-1 (top view, USB ports at the bottom). Many N16R8
boards copy it, but some do not: always go by the GPIO number printed next to the pin.

## Every GPIO in use

| GPIO | Module | Module pin |
|---|---|---|
| 1 | Screen | RESET |
| 2 | Screen | DC / RS |
| 4 | Mute button | |
| 5 | Microphone | SCK |
| 6 | Microphone | WS |
| 7 | Microphone | SD |
| 8 | Distance laser | SDA |
| 9 | Distance laser | SCL |
| 11 | Screen | SDI (MOSI) |
| 12 | Screen | SCK |
| 13 | Talk button | |
| 14 | Stop button | |
| 15 | Amplifier | BCLK |
| 16 | Amplifier | LRC |
| 17 | Amplifier | DIN |
| 18 | Amplifier | SD |
| 39 | Motor driver | IN1 (left) |
| 40 | Motor driver | IN2 (left) |
| 41 | Motor driver | IN3 (right) |
| 42 | Motor driver | IN4 (right) |
| 47 | Screen | CS |

Free: GPIO21, 10, 38, 48. Never use: 19/20 (USB), 26–37 (flash and octal PSRAM), 0/3/45/46
(start-up pins), 43/44 (USB-serial).

## Removed from this build

SH1106 OLED, both MG90S servos, the separate laser module, the second voltage converter, the main
power switch, the external fuse, the D-pad buttons and the touchscreen. Do not add them back
without changing the firmware.
