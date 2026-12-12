# Handover prompt: 3.5" TFT face on the BMO robot

Paste everything below the line into a new chat to continue the work.

---

You are continuing work on my ESP32-S3 educational robot ("BMO"). Read this whole brief before
answering. Keep explanations simple, give complete copy-paste-ready Arduino sketches, and always
separate CONFIRMED findings from ASSUMPTIONS.

## Project and rules
- Repo: `gdarkstop-tech/ecu-repot-`, branch `claude/vigilant-gauss-lvs43y` (pushing this branch
  also auto-deploys the cloud gateway, so only commit what is intended).
  Full test log: `docs/TFT_TEST.md`.
- Rules:
  - Do not change the wiring without evidence that it is needed, and ask me first.
  - Never erase flash; it holds my Wi-Fi, token and settings.
  - Keep motors and servo disabled: pins 39, 40, 41, 42, 21 and the amplifier enable pin 18 are
    held LOW.
  - Keep every service on its free plan.
  - Do not add the microphone, motors, camera or other parts unless I ask.
- I test with the Arduino IDE on Windows. The board was on COM3 last time; earlier PCs used COM7.

## Hardware
- **Board:** ESP32-S3 N16R8.
- **Screen:** 3.5" 480x320 SPI TFT, red PCB (MSP3520 style). The chip answered ID `548066`, which
  CONFIRMS it is an **ILI9488**.
- **Wiring (ESP32 GPIO → screen):**

  | Screen pin | ESP32 GPIO |
  |---|---|
  | CS | 47 |
  | RESET | 1 |
  | DC/RS | 2 |
  | SDI (MOSI) | 11 |
  | SCK | 12 |
  | SDO | 13 (connected, not used now) |
  | LED | ESP32 3.3V |
  | VCC | LM2596 OUT+ (measured 4.67 V) |
  | GND | common ground (0.00 V DC between grounds) |

  All signal HIGH levels measured about 3.2 V at the screen pins.
- **microSD card:** per `docs/WIRING.md` it shares MOSI/SCK, with CS on GPIO10. The sketches hold
  GPIO10 HIGH.
- **Arduino IDE settings:**
  - Board: ESP32S3 Dev Module, CPU 240 MHz
  - USB CDC On Boot: **Disabled**
  - Flash: 16MB, QIO 80MHz
  - PSRAM: **OPI PSRAM**
  - Partition: Default 4MB with spiffs
  - Erase All Flash Before Sketch Upload: **Disabled**
  - Upload speed: 115200
  - Board package: esp32 **2.0.17** (2.0.x; check it on each PC)
- **Libraries:**
  - **LovyanGFX 1.3.1**: all working sketches use it.
  - TFT_eSPI 2.5.43 is installed on my current PC. Its `User_Setup.h` was replaced with the robot
    settings, and the original was saved as `User_Setup_original_backup.txt` in the same folder.
- **Power-up order (important):** USB first, then the battery, then press RST/EN. The sketch sets
  up the screen only once at start, so the screen must already have power.

## Confirmed so far
1. **The white screen came from start-up timing.**
   - LovyanGFX 1.3.1 waits 64 ms after RESET, then sends Sleep Out at once.
   - The ILI9488 datasheet (V1.09, §13.4 note 7) forbids Sleep Out within 120 ms of RESET.
   - Fix: subclass `Panel_ILI9488_Timed`, which adds a 150 ms wait before the start-up list and
     sends Sleep Out + Display On again after it. With this, the screen wakes reliably.
2. **Orientation:** LovyanGFX rotation 3 (MADCTL `0xB8`, BGR) is upright. TFT_eSPI's own
   landscape rotations are a mirror image of it on this screen.
3. **DMA:** with DMA on, a picture (pushImage) became one green line. All working sketches use
   DMA off (`dma_channel = 0`).
4. **The full static face works:** SPI2, 1 MHz, mode 0, DMA off, rotation 3, sent as 24-bit RGB in
   10-row strips. That is `Robot_Face_LGFX` 6.0. It is an original robot face, not the cartoon
   character's: mint gradient, dark capsule eyes with white highlights, pink cheeks, smile.
5. **The link corrupts data:**
   - At 10 MHz only the first strip arrived (a thin green line), then nothing.
   - In the animated sketch (1.1), some eye updates arrived as stripes (corrupted pixel data) and
     as slanted copies of eyes (a corrupted drawing-window command that LovyanGFX's window cache
     then repeated).
   - Earlier at 1 MHz (tests 5.1 and 5.2), the screen sometimes kept its picture and ignored all
     new drawings ("stuck"), while the ESP32 kept sending at full speed (Serial log).
   - CONFIRMED: bits are lost or added on the wires.
   - CAUSE UNKNOWN (assumptions): ringing on long jumper wires, crosstalk in the wire bundle, or
     noise or a ground loop from the LM2596 switching regulator powering the screen.
6. **Reading from the screen (SDO → GPIO13) is unreliable:** only the first read after start-up
   answers.
7. **TFT_eSPI cross-check:** the screen turned black, then nothing more appeared. The Serial log
   was not captured.

## Files (repo paths)
- `firmware/arduino_tests/Robot_Face_LGFX/Robot_Face_LGFX.ino`: version 6.0, the static face.
  **WORKS.**
- `firmware/arduino_tests/Robot_Face_Animated/Robot_Face_Animated.ino`: version 1.2, NOT YET
  TESTED.
  - **What it does:** blinks, glances, and shows happy, surprised, sad, wink and sleep.
  - **How it reacts:** to one-letter Serial Monitor commands and to the BOOT button (GPIO0) as a
    "poke".
  - **Drawing:** redraws only the eye or mouth rectangles. A host simulation showed these partial
    redraws match a full redraw exactly.
  - **Self-healing:**
    - re-sends the drawing window for every block;
    - redraws a 4-row band every 250 ms, so the whole screen is repaired every ~20 s;
    - re-sends the screen settings every 5 s.
  - **Speed and drive:** defaults to 1 MHz with the ESP32 default pin drive (2). `speed N` and
    `drive N` restart the screen and redraw.
  - **Commands:** `b` `w` `h` `s` `d` `z` `n` · `4` `6` `8` `2` `5` (look) · `m` · `f` · `x` ·
    `?` · `speed N` · `drive N`. In the Serial Monitor, set the line ending to Newline.
- `firmware/arduino_tests/Robot_Face_Flat/Robot_Face_Flat.ino`: flat 1.0, NOT YET TESTED.
  - The simpler animated face I asked for after animated 1.2 still looked scrambled.
  - Same screen settings as 6.0. Five flat colours, painted as single-colour runs (`fillRect`).
  - Only pixels that change are sent. Every drawing window is preceded by a chip-select pulse and
    always re-sent, so a bad bit can damage at most one run.
  - Self-heals: a 4-row band every 300 ms, and the settings every 5 s.
  - Same commands as the animated sketch, plus `f` (repaint).
- `firmware/arduino_tests/Screen_Stuck_Test/Screen_Stuck_Test.ino`: version 5.3, a RESET/stuck
  diagnostic. Its last run drew the face at step 6.
- `firmware/arduino_tests/Robot_Face_TFT_eSPI/`: the TFT_eSPI test sketch, `User_Setup_BMO.h`
  (needs `USE_HSPI_PORT` on ESP32-S3 with core 2.0.x) and `Run-TftEspiTest.ps1`.
- The robot firmware's own driver, `firmware/lib/robot_hw/src/hw_tft.cpp`, already waits 150 ms
  after RESET plus a software reset. Its rotation table differs, and it has not been updated with
  these findings yet.

## What we need next
1. **Run animated 1.2 at 1 MHz for 2–3 minutes.** Does scrambled content still appear? Does it
   clean itself within ~20 s?
2. **Answers still missing:**
   - Which SPI speed were the animated 1.1 photos taken at?
   - Is the LM2596 output ALSO wired to the ESP32's 5V pin? (If yes, be careful before moving the
     screen's VCC there.)
   - Test 5.3: did the screen turn white at steps 2 and 5, and did the red band show at step 4?
3. **Remove the cause of the corrupted bits.** These are wiring changes; ask me first, one at a
   time, easiest first:
   1. Power the screen VCC from the ESP32's 5V pin instead of the LM2596 (one wire; keep GND).
   2. Shorten the SCK wire and keep it away from the bundle.
   3. Add a 47–100 Ω series resistor on SCK at the ESP32 end.
4. **Then raise the SPI speed step by step** (2, 4, 6, 8 MHz) to the fastest clean speed. Smooth
   blinking needs about 4 MHz or more. One blink frame is about 13,600 pixels: ~33 ms at 10 MHz,
   ~82 ms at 4 MHz, ~326 ms at 1 MHz.
5. **Later, only when I ask:**
   - Move the working settings into the robot firmware (`hw_tft`).
   - Make the face react to the robot's sensors (microphone, VL53L0X distance sensor, Xbox
     controller).
6. **Older tasks not started (do not start without asking):**
   - The remaining 8 games.
   - Gateway 0.7.3 (Retry-After handling).
   - Firmware conversation / network / audio fixes.
   - An original adventure game.
