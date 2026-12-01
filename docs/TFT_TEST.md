# Testing the 3.5" ILI9488 display (`tft_diag`)

`tft_diag` tests only the display. It doesn't use Wi-Fi, audio or the robot's settings. Motor and
servo pins are held LOW and the amplifier stays off. Your Wi-Fi, token, voice and game stats are
kept: uploading never touches the settings area, so do **not** use "Erase Flash".

Wire the display as in [WIRING.md](WIRING.md) (section "3.5\" ILI9488 TFT").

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
