# BMO Mini Games

The games are one display-independent **arcade** (`firmware/lib/robot_games/src/arcade.h`).
It owns every game and all the screen state: menu pages, game setup, playing, pause and stats.
It takes the controllers' input once per frame and runs the games and BMO's turns.

A screen only **reads** that state and draws it, so the same games run on two screens:

| Screen | Status |
|---|---|
| 3.5" ILI9488, 480×320 colour, the official target | `ui::drawArcade` (`lib/robot_gfx`): anti-aliased colour, follows the owner's reference designs. The ILI9488 driver is written when the screen is connected. |
| 1.3" SH1106, 128×64 black and white, now | `robot::drawArcadeOled` (`lib/robot_ui`): a simplified version of the same screens. |

## Games

| Page | Game | Players | Status |
|---|---|---|---|
| 1 | Chess | vs BMO (3 levels) or 2 players | ✅ full rules, BMO's own engine (perft-verified) |
| 1 | Tic-Tac-Toe (XO) | vs BMO or 2 players | ✅ BMO on Hard never loses (exhaustive test) |
| 1 | Snake | 1 | ✅ |
| 1 | 4 in a Row | vs BMO or 2 players | ✅ |
| 1 | Ping Pong | vs BMO or 2 players | ✅ |
| 1 | Bricks · Simon Says · Blocks | 1 | ⏳ shown as "Soon" |
| 2 | Memory Game | 1 or 2 players | ✅ |
| 2 | Rock Paper Scissors · Reaction Time · Checkers · Tank Battle (2-player shooter) · Snake Battle | 1–2 | ⏳ shown as "Soon" |

Games are named generically ("4 in a Row", "Ping Pong", "Bricks", "Blocks"): the mechanics are the
classics, the names and artwork are BMO's own.

## Controls (Xbox controller)

| Where | Controls |
|---|---|
| Menu | D-pad or left stick: choose (hold to repeat). **A** open. **X** other page. **Y** stats. |
| Setup | Up/down: *Play vs BMO* / *Play with friend* / *BMO's level*. Left/right: level. **A** start. **B** back. |
| Playing | Each game's controls. **Menu** pauses: *Resume*, *Restart*, *Main menu*. |
| Two players | Player 2 uses controller 2 when it is connected; otherwise both players share controller 1. |

## Try it on the robot now (OLED)

The `games` firmware runs the arcade with Xbox controllers and the OLED.
- It does not touch the motors, servo, Wi-Fi or microphone.
- Motor and servo pins are held LOW from the first line.

```bash
cd firmware
```

```bash
pio run -e games -t upload
```

```bash
pio device monitor -e games
```

Pairing works like `pad_diag`:
1. On the first start, pairing opens by itself. Later, hold the robot's button for about 1 s.
2. Hold the controller's pairing button until the Xbox logo flashes fast.

Stats are kept in flash, saved only after a game ends. To go back to the voice robot, flash
`pio run -e robot -t upload`.

## What is verified, and how

| Claim | Evidence |
|---|---|
| Game rules and BMO's play | `test_games` (21 tests): chess perft on 6 published positions, every way a chess game ends, XO exhaustive, 4 in a Row wins and blocks, Memory, Snake, Pong |
| Menus, setup, pause, stats, BMO's turns, shared controller | `test_arcade` (7 tests) drive the arcade exactly like a controller |
| Colour drawing | `test_gfx`: strip drawing is byte-identical to full-screen drawing on every screen; renders in `docs/media/hq/`, a recorded session in `docs/media/hq_arcade_session.gif` |
| OLED drawing | renders by the real U8g2 code: `docs/media/oled_arcade.png`, session `docs/media/oled_arcade.gif` (`make -C firmware/sim arcade-oled`) |
| Builds | `games`, `robot`, `pad_diag`, `diag` and `hq_bench` build for the ESP32-S3 N16R8 |
| **Not yet verified** | playing on the physical robot (controllers + OLED), and BMO's chess thinking time on the ESP32. `hq_bench` prints that time on your board. |
