# Testing the 3.5" ILI9488 display (`tft_diag`)

`tft_diag` tests only the display. It doesn't use Wi-Fi, audio or the robot's settings. Motor and
servo pins are held LOW and the amplifier stays off. Your Wi-Fi, token, voice and game stats are
kept: uploading never touches the settings area, so do **not** use "Erase Flash".

Wire the display as in [WIRING.md](WIRING.md) (section 3.5" ILI9488 TFT).

## Commands (Windows PowerShell, on Abdo's laptop)

```powershell
cd C:\Users\gdark\OneDrive\Documents\robot-latest
```

```powershell
git pull
```

```powershell
..\robot.venv\Scripts\python.exe -m platformio run -d firmware -e tft_diag -t upload --upload-port COM5
```

```powershell
..\robot.venv\Scripts\python.exe -m platformio device monitor -d firmware -e tft_diag --port COM5
```

The folder is inside OneDrive. If a build fails with "file in use" or "access denied", pause
OneDrive syncing while you build.

## What to check

Short press the robot's button for the next screen, long press for the previous one. You can also
type a letter in the monitor:

| Key | Does |
|---|---|
| `n` / `p` | next / previous screen |
| `r` | rotation (landscape → landscape turned over → portrait → portrait turned over) |
| `b` | swap the colour order (BGR / RGB) |
| `i` | colour inversion on/off |
| `s` | next SPI clock (20 → 26.7 → 40 → 80 MHz) |
| `w` | **save** rotation, colour order, inversion and clock (the robot will use them later) |
| `m` | memory report |

| # | Screen | Pass if |
|---|---|---|
| 1-3 | Red, green, blue | Each is that pure colour. If red looks blue, press `b`. If colours look like a photo negative, press `i` |
| 4-5 | White, black | White is even with no tint; black is dark apart from backlight glow; no stuck pixels |
| 6 | Colour bars + ramps | Bars read white, yellow, cyan, green, magenta, red, blue, black; each ramp steps evenly from dark to bright |
| 7 | Orientation | "TOP-LEFT" is at the top left and the arrow points up. Otherwise press `r` until it is |
| 8 | Text | Every line is sharp and readable |
| 9 | Shapes | Edges are smooth, with no stair steps |
| 10 | Animation | The ball moves smoothly; the label shows fps for full-frame and partial redraw |
| 11-13 | BMO screens | Menu page 1, menu page 2 and chess look like the pictures in `docs/media/hq/` |
| 14 | SPI sweep | Each clock (20, 26.7, 40, 80 MHz) shows its own pattern for 3 s. Note the fastest one with no noise or shifted lines |

At the end, choose the fastest clean clock with `s`, then press `w`. Send back the monitor lines that
start with `{"evt":"tft"`, `{"evt":"spi"`, `{"evt":"anim"` and `{"evt":"memory"`, together with what
you saw on each screen.

## The screen stays white (backlight on, no picture)

White means the backlight works but the panel never received a valid setup. `tft_diag` 0.2.0
narrows it down by itself. On a PC without PlatformIO, use the Arduino IDE sketch below instead.

1. **Restart loop?** The first monitor line is `{"evt":"boot_info","reset":...,"boot_count":...}`.
   - If `boot_count` keeps going up by itself, the board is restarting: that alone gives a flickering white screen.
   - `brownout` means power dips: try another USB cable or port, or power the display's VCC from 5V (this module has its own regulator).
2. **Slow test.** Right after boot, the firmware paints the screen **red, green, blue** (about 2 s
   each) using plain pins, without the SPI hardware.
   - Colours appear: the wiring and the panel are fine, and any later problem is clock speed (type `s` for a slower clock).
   - Still white: it's the wiring, CS or power. Go to step 3.
3. **Wiring.** This module has *two* SPI pin groups on one header: the display's (**SDI**, **SCK**) and the touch chip's (T_DIN, T_CLK). MOSI must go to **SDI** and the clock to **SCK**, never to the T_ pins. Also check CS→47, DC/RS→2, RESET→1, VCC→3V3, GND→GND, LED→3V3.
4. **CS pin.** On an "N16R8V" module GPIO47 is 1.8 V and the display may not see it. Move the CS wire to **GPIO10** and type `c`: the slow test runs again on GPIO10. If that works, type `w` to keep it.
5. **Read-back (optional).** Wire the display's **SDO** to **GPIO13** and type `x`.
   - The `slow_test` line then shows `power_mode_after` **0x9C** and `colmod` **0x66** when the panel understood the setup.
   - All zeros means SDO isn't connected; judge by the colours instead.

### LovyanGFX sketches: white because of start-up timing

Found while testing the Arduino IDE sketches with LovyanGFX 1.3.1:

- **Confirmed:** the panel answers its ID as `548066`, so it is an ILI9488.
- **Confirmed:** the ILI9488 datasheet (V1.09, section 13.4, note 7) says the Sleep Out command
  cannot be sent within **120 ms** of releasing RESET.
- **Confirmed:** LovyanGFX 1.3.1 waits **64 ms** after RESET, and its ILI9488 start-up list sends
  Sleep Out almost straight away.
- **Likely cause, not yet confirmed on the hardware:** the early Sleep Out is ignored. The panel
  stays asleep and shows white, although it still accepts commands.
  - This fits with the ILI9481 driver always showing colours: it sends Sleep Out a second time,
    about 190 ms after RESET.

[`Robot_Face_LGFX`](../firmware/arduino_tests/Robot_Face_LGFX/Robot_Face_LGFX.ino) 5.0 therefore:

1. waits 150 ms after RESET before the first start-up command;
2. sends Sleep Out and Display On once more after the start-up list.

The robot firmware's own driver (`lib/robot_hw/src/hw_tft.cpp`) already waits 150 ms after RESET,
then sends a software reset and waits another 150 ms.

**Result of 5.0:** the panel woke up and showed black and the 5 squares. Before this change, the
ILI9488 driver had almost always given a white screen.

The smooth face, sent as a picture, came out as one green line instead:

- Everything that appeared was drawn with LovyanGFX fills, which feed the SPI registers from the
  processor.
- With DMA on, pictures go through the DMA engine instead.
- 5.1 turns DMA off (`dma_channel = 0`) as the only change. It also draws a face from filled
  shapes before the smooth face.

**Result of 5.1:** the screen stayed on the squares.

- The Serial Monitor shows the ESP32 sent both faces at full speed, so the sketch did not stop.
- The screen stayed awake and kept its picture, but stopped taking new drawings right after the
  squares.
- The last chunk of the orange square came out in the wrong colour.

5.2 keeps the simple face (no reset), then pulses RESET, runs the start-up commands again and
draws the smooth face. It tests whether a reset brings the screen back.

**Result of 5.2:** the squares stayed, so a reset and restart did not bring the drawing back.

5.3 shows each step as a big change on the screen. It relies on one fact: after a RESET pulse
with nothing else sent, a working ILI9488 turns white.

1. It checks that the chip turns white before the stuck point.
2. It draws a red band after the squares, to see if drawing still works.
3. It checks whether the chip still turns white after the stuck point.

If the chip ignores RESET after the stuck point, the chip itself has stopped (power or a frozen
chip). If it turns white, the chip is alive and only the data link is stuck.

### Cross-check with TFT_eSPI

[`Robot_Face_TFT_eSPI`](../firmware/arduino_tests/Robot_Face_TFT_eSPI/Robot_Face_TFT_eSPI.ino)
runs the same steps with TFT_eSPI 2.5.43, a library written completely differently from LovyanGFX:

- It waits 150 ms after RESET.
- On this 18-bit screen, it sends every byte through the standard Arduino SPI library, without DMA.

If TFT_eSPI draws every step, the fault is in how LovyanGFX talks to this screen. If it also gets
stuck, the fault is in the hardware.

**Setup:** TFT_eSPI reads its settings from the library folder. Copy
[`User_Setup_BMO.h`](../firmware/arduino_tests/Robot_Face_TFT_eSPI/User_Setup_BMO.h) over
`Documents\Arduino\libraries\TFT_eSPI\User_Setup.h`. If you skip this, the sketch stops at
compile time with a message.

**Two settings matter:**

- `USE_HSPI_PORT` is required on the ESP32-S3 with Arduino core 2.0.x. Without it, TFT_eSPI's
  default port points at register address 0 there and crashes.
- The sketch sets the orientation byte to `0xB8`. This is the orientation proven with LovyanGFX
  (rotation 3). TFT_eSPI's own landscape rotations are a mirror image of it on this screen.

**Result:** on the PC where it was run, the screen turned black and nothing more appeared. The
Serial log of that run was not captured, so it is not known whether the ESP32 finished every step.

### Working setup (2026-12-12)

5.3 ran every step on the ESP32 (Serial log), and the full smooth face appeared at the end, upright
and in the right colours. These settings are now used in
[`Robot_Face_LGFX`](../firmware/arduino_tests/Robot_Face_LGFX/Robot_Face_LGFX.ino) 6.0, which only
draws the face:

| Setting | Value |
|---|---|
| Chip | ILI9488 (ID `548066`) |
| Library | LovyanGFX 1.3.1 |
| Bus | SPI2, 1 MHz, mode 0, DMA off |
| Pins | SCK 12, MOSI 11, DC 2, CS 47, RESET 1; MISO not used |
| Start-up | 150 ms wait after RESET before the start-up list, plus a second Sleep Out / Display On |
| Orientation | Rotation 3 (MADCTL `0xB8`), BGR |
| Colour | 18-bit (`COLMOD 0x66`). The face is sent as 24-bit RGB in 10-row strips. |
| Power order | USB first, then the battery, then press RST/EN, so the sketch starts with the screen powered |

**Still open:**

- 5.1 and 5.2 stopped taking new drawings after the squares. The cause is not known.
- 5.3 includes a RESET and restart before the face, and its answers to steps 2, 4 and 5 have not
  been reported yet.
- Two things changed before the run that worked: the PC and board settings, and the power order
  (USB, then battery, then RST).
- [`Screen_Stuck_Test`](../firmware/arduino_tests/Screen_Stuck_Test/Screen_Stuck_Test.ino) keeps
  the 5.3 diagnostic in case the problem comes back.
- Speeds above 1 MHz have not been tested with these settings.

### Animated face

[`Robot_Face_Animated`](../firmware/arduino_tests/Robot_Face_Animated/Robot_Face_Animated.ino)
uses the same screen settings as 6.0. It adds:

- **Idle life:** random blinks (some double), glances, and a rare smile.
- **Expressions:** happy (arc eyes, big smile), surprised (bigger eyes, "O" mouth), sad, wink and
  sleep.
- **Reactions:** to one-letter commands typed in the Serial Monitor, and to the board's BOOT button
  (GPIO0), which acts as a "poke".

**How it draws:**

- Only the rectangles that change are redrawn: an eye (union of the old and new eye boxes), or the
  mouth.
- Over an 87-step sequence, a host simulation showed the partial redraws match a full redraw
  exactly.
- One blink frame is about 13,600 pixels: about 33 ms at 10 MHz, 82 ms at 4 MHz, or 326 ms at
  1 MHz.

**Speed:**

- The screen starts at 1 MHz, then switches to 10 MHz for the animation.
- 10 MHz has not been proven on this wiring yet. `speed N` in the Serial Monitor changes the speed
  at run time and redraws the whole face, so a bad speed can be undone without re-uploading.

**Precaution:** GPIO10 (the microSD chip select) is held high, so a connected card ignores the screen
traffic.

**Result of animated 1.0:** at 10 MHz the screen showed only a thin green line at the top (the
face's first strip), then took nothing more. This looks like the same "stops taking drawings"
behaviour, triggered at once by the higher speed. Version 4.x at 4 MHz showed a similar green line
at the top.

**Animated 1.1:**

1. Animates at 1 MHz by default, the proven speed. A blink frame takes about 0.3 s, so blinks look
   jerky.
2. Drives SCK, MOSI, DC and CS with the gentlest pad strength (`gpio_set_drive_capability`, level
   0). Slower edges ring less on long jumper wires. This is software only, with no wiring change.
3. `speed N` and `drive N` restart the screen first, so a failed speed cannot leave it stuck. The
   speed can then be raised step by step.
4. Fixes a 1.0 bug: after a RESET, LovyanGFX could skip re-sending the drawing window, which the
   restarted chip has forgotten. The cached window is now cleared after every restart.

**Result of animated 1.1** (photos; the speed and drive used were not reported): the face drew and
animated, but some updates arrived scrambled.

- **An eye box full of stripes:** pixel data was corrupted inside a correct window.
- **Slanted copies of eyes and a striped band between them:** a corrupted drawing-window command,
  repeated by LovyanGFX's window cache.
- **Conclusion:** bits are being lost or added on the wires between the ESP32 and the screen. This
  is also the most likely cause of the earlier "stops taking drawings" behaviour.
- **Not known yet:** the cause. Candidates are ringing on long wires, crosstalk in the wire bundle,
  or noise or a ground loop from the LM2596 switching regulator that powers the screen.

**Animated 1.2** adds self-healing and returns to the default pin strength (drive 2), which every
clean run used:

1. The drawing window is re-sent before every block.
2. A 4-row band of the face is redrawn every 250 ms, so the whole screen is repaired every ~20 s.
3. Orientation, colour format, normal mode and display-on are re-sent every 5 s.

This hides the damage; it does not remove the cause. Wiring changes to try are listed in the chat
(screen power from the ESP32's 5 V, a shorter SCK wire, a series resistor on SCK). None has been made
yet.

## On another PC: Arduino IDE sketch

[`firmware/arduino_tests/BMO_TFT_Test/BMO_TFT_Test.ino`](../firmware/arduino_tests/BMO_TFT_Test/BMO_TFT_Test.ino)
runs the same checks without PlatformIO and without extra libraries. It needs no PSRAM, so a wrong
memory setting can't make it restart. Each round, the Serial Monitor (115200) says what the screen
should show:

1. **Step 1:** a slow test with plain pins. It shows red, green and blue, and reads the panel's reply if SDO is wired to GPIO13.
2. **Step 2:** SPI hardware at 8 MHz. It shows red, green, blue, white, black, then 8 colour bars and a moving square.
3. **Step 3:** a minimal setup for the ST7796 chip used on some other 3.5" boards. On an ILI9488 this step shows wrong colours, which is expected.

Tools menu settings:

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Disabled when using the board's COM/UART port |
| Flash Size | 16MB |
| PSRAM | OPI PSRAM |
| Erase All Flash Before Sketch Upload | **Disabled**, which keeps Wi-Fi, token, voice and game stats |

Uploading the sketch replaces the robot firmware. Upload the robot firmware again from the laptop
afterwards.

### Flat-colour animated face

Animated 1.2 still looked scrambled on the hardware. As requested, there is now a simpler animated
face:
[`Robot_Face_Flat`](../firmware/arduino_tests/Robot_Face_Flat/Robot_Face_Flat.ino). It uses the same
proven screen settings as 6.0 (1 MHz, DMA off, rotation 3, timed start-up).

**How it draws:**

- Five flat colours, with no gradients or anti-aliasing.
- The screen is painted as runs of one colour (`fillRect`).
- When the face changes, only pixels whose colour changes are sent.
- Every drawing window is preceded by a chip-select pulse and always re-sent, so a corrupted bit
  can damage at most one run.
- A 4-row band is repainted every 300 ms, and the settings are re-sent every 5 s.

**Host checks:**

- Over 33 steps, sending only changed pixels matched a full render exactly.
- Data at 1 MHz:

| What | Time |
|---|---|
| Face painted on the mint start-up screen | 0.44 s |
| A whole blink (both eyes) | 0.6 s |
| A glance (eyes jump 14 px) | 0.2 s |
| An expression change | ~0.25 s |
| A healing band | 50 ms |

**Expressions:** happy, surprised, sad, wink and sleep. Closed eyes are drawn as curved lines.

**Not yet run on the hardware.**

**Result of flat 1.0:** it worked at first. After a lot of movement it slowly filled with coloured
lines and froze, getting worse over time.

- Two libraries, three drawing methods and 1 MHz have all ended up corrupted.
- **Conclusion:** the fault is the electrical link, not the drawing code. The likely causes are
  power or ground noise (an LM2596 switching supply, with two power sources joined by long wires)
  or a loose contact.
- **Wiring test proposed:** power the screen from the ESP32's 5 V with a short, direct GND, with the
  LM2596 disconnected.

**Flat 1.1** adds a stop-gap. Every 60 s it pulses RESET, re-sends the start-up commands and
repaints the whole face: a short white flash, then about 4 s of repainting.

**Result of flat 1.1:** the user reported that the ESP32 board's 5 V pin gives no power, so the
screen stays on the battery and LM2596. The lines remained, and the screen then turned white.

- The quick restart used in 1.1 (a RESET pulse plus the start-up list without the library's own
  reset) had never been proven, and is the likely cause of the white screen.

**Flat 1.2** uses the full start-up for the minute restart: the same `tft.init()` that works at every
boot (white flash, mint fill, then the face).

**Next wiring test:** power the screen's VCC from the ESP32's **3V3** pin instead of the LM2596, with a
short, direct GND. This puts the screen and the ESP32 on the same supply.

**Result of flat 1.2:** the best run so far (smooth, fast animation, with a small pause at each
minute restart), but lines still appeared after a long time. VCC from the ESP32's 3V3 did not power
the screen, so it stays on the battery and LM2596.

**Flat 1.3:**

- Every 2 s it re-sends **all** of LovyanGFX's ILI9488 start-up settings (power control, VCOM,
  frame rate, inversion, display function, entry mode, adjust control 3, MADCTL/COLMOD, normal mode,
  idle off, inversion off, display on). The values are the same, so nothing visible changes. This
  repairs a corrupted register, which repainting cannot.
- The full restart (the ~4 s pause) runs every 2 minutes instead of every minute.

**Cheap hardware steps that keep the LM2596:**

- A 100 µF capacitor and a 0.1 µF capacitor across the screen's VCC and GND pins.
- Keep the LM2596 module (its coil gives off noise) away from the screen's signal wires.
- A short, direct GND wire between the screen and the ESP32.
- A 47–100 Ω resistor on SCK at the ESP32 end.

**Result of flat 1.3:** the lines still came after a long time.

- Every software protection is now in place: changed pixels only, a chip-select pulse and a fresh
  window per run, band repaint, all settings re-sent every 2 s, and a full restart every 2 min.
- **Conclusion:** the remaining cause is electrical.

**Flat 1.4** adds `drive N` (0–3) to set the strength of the signal pins (SCK, MOSI, DC, CS, RESET)
at run time. Gentler edges ring less on long wires.

**Hardware steps, in order:**

1. A capacitor (100–470 µF, plus 0.1 µF if available) across the screen's VCC and GND.
2. The LM2596 moved away from the screen wires, with a short, direct common GND.
3. Short wires, and no loose breadboard contacts.
4. A 47–100 Ω resistor in SCK at the ESP32 end.

**Video of flat 1.3 / 1.4 (default drive):**

- The face is drawn correctly at first.
- Over time, one-pixel lines and displaced pieces of the eyes build up: near the top-left corner,
  to the right of the right eye, and as chunks shifted sideways at the left eye.
- **Reading:** these are runs drawn at the **wrong position**. The drawing-window bytes (CASET /
  PASET) were corrupted on the wires.
- The video shows long jumper wires looping together over a breadboard. Crosstalk from SCK into
  DC/CS, or LM2596 noise, is the likely cause; this is not proven.

**Flat 1.5:** every drawing window is sent twice, after the CS pulse. A corrupted first copy is
replaced by the second before any pixel is written, so misplaced runs should become much rarer.
This costs about 10 % speed.
