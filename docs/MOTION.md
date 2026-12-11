# Movement: two wheels, one servo, optional distance sensor

Status (firmware 0.7.0): **implemented, compiled, unit-tested on the host (23 tests).
Not tested on hardware.** Nothing here has been run on a real board yet.

## Parts and wiring

| Part | Connection | Notes |
|---|---|---|
| DRV8833 AIN1 / AIN2 | GPIO39 / GPIO40 | left wheel |
| DRV8833 BIN1 / BIN2 | GPIO41 / GPIO42 | right wheel |
| DRV8833 VM | 4×AA NiMH pack + (through its switch) | motor power, never from the ESP32 |
| DRV8833 GND | pack − **and** ESP32 GND | common ground; the + rails stay separate |
| DRV8833 nSLEEP | leave as on the module (pulled high) | |
| MG90S signal | GPIO21 | |
| MG90S + / − | 4×AA pack + / − | not the ESP32's 3.3 V or 5 V pins |
| VL53L0X SDA / SCL | GPIO8 / GPIO9 (shared with the display) | optional, address 0x29, VIN 3.3 V |

Put a 100–470 µF capacitor across the pack at the DRV8833 and the servo: TT motors and the
MG90S pull current spikes. Optional: 10 kΩ from each DRV8833 IN pin to GND.

## Safety rules (all in `firmware/lib/robot_logic/src/motion.h`, unit-tested)

- **Off by default.** `motion off` / `servo off` until a person turns them on.
- **Nothing moves at boot.** Motor pins are driven LOW first thing in `setup()`; GPIO39–42
  float at reset and the DRV8833's pull-downs keep the motors coasting. No move is accepted
  in the first 3 s, and the servo gets no pulse for 2 s.
- **Every move is time-bounded** (default 0.8 s, max 3 s). There is no "drive until stopped".
- **Speed is capped** (`max_speed`, default 80 %) and **ramped** (0→100 % in 0.3 s).
- **Obstacle**: with a VL53L0X, forward is refused and stopped closer than `obstacle_mm`
  (default 150). Backing away and turning stay possible.
- **Emergency stop**: pressing the mute button while anything moves stops it (it does not
  toggle mute then) and refuses new moves for 1 s. `{"cmd":"stop"}` always works.
- **Watchdog**: if the main loop stops updating the outputs for 300 ms, a timer outside the
  loop cuts the motors and the servo, and the move does not resume.
- **No network needed** for any of this. Stopping never depends on Wi-Fi or the gateway.
- The microphone ignores sound while anything moves (motor noise).
- Servo: limited to `servo_min`..`servo_max` (default 30–150°), eased, at most 120°/s; the
  pulse stops 0.5 s after arriving (no buzzing).

## Commands (USB debug link)

```
{"cmd":"config","key":"motion","value":"on"}      wheels on (saved)
{"cmd":"move","dir":"forward","speed":50,"ms":600} forward|backward|left|right (back, fwd)
{"cmd":"stop"}
{"cmd":"config","key":"servo","value":"on"}
{"cmd":"servo","deg":120}   or   {"cmd":"servo","gesture":"nod"}   (home|nod|wave)
{"cmd":"distance"}
```

Settings: `motion`, `servo` (on|off), `servo_min`, `servo_max`, `servo_home` (0–180, min <
max, home inside), `max_speed` (20–100), `obstacle_mm` (50–1000), `motor_invert`
(none|left|right|both, for a motor wired the other way round).

Replies: refused moves answer `motion_disabled`, `not_armed`, `cooldown`, `obstacle`;
`{"evt":"motion",...}` reports each start and stop with its reason; `status` has a `motion`
object (wheels, servo, drive, last_stop, tof, distance_mm, watchdog_trips).

## First test on the bench (wheels off the ground)

With `python tools/robot_console.py` (shortcuts shown; `set` = config).

1. Robot on a box, wheels free. Pack switch OFF. Flash, open the console.
2. `status`: `motion.wheels` false. Pack switch ON. Nothing turns.
3. `set motion on`, then `move forward 40 500`: both wheels turn forward ½ s. If one turns
   backwards, `set motor_invert left` (or right).
4. `move left`: left wheel back, right wheel forward. Then press the mute button during a
   `move forward 40 3000`: it stops at once.
5. Servo: set the limits for your linkage first, then `set servo on`, `servo 90`.
