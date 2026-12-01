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
narrows it down by itself. Use this firmware rather than an Arduino IDE sketch: it is built with the
right N16R8 settings (16 MB flash, octal PSRAM); a sketch built for "4 MB" restarts in a loop.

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
