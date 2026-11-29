# Xbox controller — test firmware, pairing and checks (Phase 2)

The controller is tested with a **separate firmware, `pad_diag`**, so the working AI firmware stays
untouched until the controller is proven on your board. `pad_diag` uses **NimBLE-Arduino 2.5.2 on
the same Arduino core** as the robot firmware (no framework change).

> **Status:** built and unit-tested; **not yet run on the physical board or with a controller.**
> The wheel outputs are **simulated**: no motor or servo pin is ever driven HIGH (GPIO39-42 and
> GPIO21 are held LOW from the first line of the firmware).

![Controller diagnostic screen, rendered by the firmware's own drawing code](media/pad_diag.png)

*Rendered on a PC by the pad_diag drawing code (`firmware/sim`), not a photo.*

## 1. Before you start

1. **Update the controller's firmware** (model 1708 needs firmware 5.x for Bluetooth LE): on a
   Windows PC, install **Xbox Accessories** from the Microsoft Store, connect the controller by USB,
   and choose *Update*. The ESP32-S3 has no Bluetooth Classic, so an old controller firmware will
   not connect at all.
2. Fresh AA batteries (or a charged battery pack) in the controller.
3. The board on PC USB with the OLED, microphone, amplifier, speaker, button and VL53L0X connected
   (as now). **Motors, driver and servo stay disconnected.**

## 2. Flash pad_diag (your decision; it replaces the robot firmware until you flash it back)

Your Wi-Fi, gateway URL, device token and controller pairings live in the board's NVS memory and
**are kept** across flashing.

```bash
cd firmware
pio run -e pad_diag -t upload
pio device monitor
```

Or let the guided test do it (section 4): `python tools/controller_check.py --flash`.

The first line in the monitor is the boot report, e.g.
`{"evt":"boot","fw":"0.8.0-paddiag","oled":true,"tof":true,"ble":true,"motor_pins":[39,40,41,42],"servo_pin":21,"actuators":"held_low"}`.

## 3. Pair a controller

Pairing is **authorized**: a new controller is accepted only while the pairing window is open
(60 s). Controllers paired before reconnect by themselves at any time.

1. Open the window: hold the robot's **mute button for 2 s**, or type `pair` in the monitor.
   (On the very first start, with no paired controller, the window opens by itself.)
2. Turn the controller on (Xbox button), then **hold the small pair button** on its top edge until
   the Xbox logo **flashes fast**.
3. The OLED shows `P1 87% -52` (battery %, signal dBm) and the controller's sticks and buttons.

Second controller: open the window again and repeat — it becomes **P2**. Player 1 drives; player 2
can never drive (it joins games later), but **its B button still stops the robot**.

### What the screen shows

| Area | Meaning |
|---|---|
| top line | P1 / P2: battery %, signal (dBm); underlined = the player shown below; `PAIR 42` = seconds left in the pairing window |
| circles | left / right stick (filled dot = stick clicked) |
| bars beside them | LT / RT trigger |
| boxes | LB, View, Xbox, Menu, RB, D-pad, A B X Y (filled = held) |
| L / R bars | **simulated** wheel commands (centre = stop) |
| `SIM driving` | motor-safety state: locked, wait_neutral, ready, driving, estop, game |
| `clear 64cm` | distance sensor: clear / obstacle / stale / fault with the distance |
| bottom | reports per second, longest gap between reports, operating mode |

Short press of the robot's button switches the view between P1 and P2.

### Controls (driving mode)

| Control | Effect (simulated) |
|---|---|
| Left stick | drive and steer; sideways only = turn on the spot |
| RT / LT | more speed / precision (LT wins) |
| B | **emergency stop** (latched; any controller) |
| hold A 1 s, stick centred | clear the emergency stop |
| View | next mode: drive → menu → companion → game (game mode switches the motors off) |
| X, Y, LB, RB, Menu, D-pad | reported as actions (mute, camera, faces, menu, navigation) — used by the robot firmware in Phase 3 |

Driving is **locked** until you type `drive_auth on` (it authorizes the *simulated* outputs only),
and the stick must be centred first.

### Monitor commands

`pair` · `pair off` · `forget` (delete all pairings) · `view 1|2` · `mode drive|menu|companion|game` ·
`raw on|off` (hex of every report) · `stats` · `drive_auth on|off` · `estop` · `estop off` ·
`wifi on|off` (Wi-Fi + Bluetooth coexistence check with your stored Wi-Fi) · `help`

## 4. The guided test (writes a dated report)

```bash
python tools/controller_check.py --flash          # flash pad_diag, then test one controller
python tools/controller_check.py --two --wifi     # later: + second controller, + Wi-Fi together
```

It asks you to press every button, move each stick to its limits, hold the stick still, drive the
simulated wheels with the sensor clear and with your hand in front of it, press B, clear the stop,
turn the controller off and on again, and (with `--two`) pair a second controller. Each item is
PASS / FAIL with its measurement in `reports/verification-controller-*.md`. Please send me that file.

## 5. Back to the robot firmware

```bash
cd firmware
pio run -e robot -t upload
```

## 6. Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| Nothing connects, logo flashes slowly | The controller searches for its last host. Hold the pair button until the logo flashes **fast**. |
| `{"evt":"ble","info":"connect_failed"}` repeatedly | Old controller firmware (no BLE) — update with Xbox Accessories. |
| `secure_failed` | Pairing refused: type `forget`, then pair again; on the controller, pair again too. |
| `refused` | The pairing window was closed, or two controllers are already paired (`forget` to start over). |
| A button never shows | Type `raw on`, press it, and send me the `raw` lines — the report layout is then checked. |
| Short gaps, many disconnects | Move closer, check batteries; with `wifi on` compare gaps (radio shared by Wi-Fi and BLE). |
| `"decoded":false` raw lines | The controller sends a report layout this firmware does not know yet: send me those lines. |

## 7. How it is built (for the next phases)

```
lib/robot_logic/src/xbox_report.*   report decoding (1708 + Series X|S layout), unit-tested
lib/robot_logic/src/pad_hub.*       pairing policy, players, drive feed, e-stop, link stats, unit-tested
lib/robot_logic/src/gamepad.*       mapping per mode, dead zones, edges, player slots (Phase 1)
lib/robot_logic/src/motor_safety.*  the only path to the wheels (Phase 1)
lib/robot_ble/src/ble_pads.*        NimBLE driver: scanning, bonding, notifications (own task)
lib/robot_ui/src/pad_screen.*       the OLED diagnostic screen
src/pad_diag/main.cpp               this firmware
```

Bluetooth work runs in its own FreeRTOS task and NimBLE's host task; the main loop only reads
mailboxes, so the display, distance sensor and motor safety never wait for Bluetooth. A lost link is
noticed after the supervision timeout (requested 500 ms) and stops the wheels; input that stops
arriving for 1.5 s counts as neutral; MotorSafety's own 250 ms command timeout stays on top.
