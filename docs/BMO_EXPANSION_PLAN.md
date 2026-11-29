# BMO expansion — audit, plan, and Phase 1 status

Firmware **0.7.0** · Gateway **0.7.0** · 2026-11-29

This document covers the controller, movement, gaming and AI-engine expansion. It records what
the repository actually contains, the GPIO audit, the decisions taken (and the ones still open),
the phased plan, and exactly what Phase 1 delivered and how it was verified.

> **Nothing in this phase was run on the physical robot.** "Tested" below means host unit tests,
> the host simulator (same robot code), a local gateway over real HTTP, and ESP32-S3 builds.
> Motors and servo are **not** driven by any firmware in this repository: the wheel outputs are
> simulated.

---

## 1. Audit of the existing project

| Area | What exists (before this phase) | How it was verified |
|---|---|---|
| Build | PlatformIO `espressif32@6.13.0` (Arduino core 2.0.17), envs `diag`, `robot`, `native`; N16R8 board file (16 MB QIO flash, 8 MB OPI PSRAM) | builds |
| Firmware | `robot_logic` (portable: state machine, USB JSON protocol, VAD, conversation loop, offline tutor, gateway-reply parser, face model + painter), `robot_ui` (SH1106 screens via U8g2), `robot_hw` (OLED, button, I2S mic/speaker, Wi-Fi, NVS settings, HTTPS gateway client) | 114 host tests, simulator |
| Audio | INMP441 on I2S0 (GPIO5/6/7), MAX98357A on I2S1 (GPIO15/16/17, enable GPIO18), PCM streamed from the gateway | your report: English speech heard |
| AI gateway | FastAPI on Vercel (stateless: sealed conversation context + sealed audio tickets), Groq Whisper STT, Groq `openai/gpt-oss-120b`, Groq Orpheus voices (EN + Arabic Saudi), deterministic tutor, child-safety filters, personality reactions | 215 tests (providers mocked) |
| Arabic | Text shaped for the OLED; speech requested from `canopylabs/orpheus-arabic-saudi`, voice `lulwa` | your report: Arabic text shown, **Arabic not spoken** |
| Memory | Session memory travels with the robot as an encrypted token (no database) | tests |
| Secrets | Only in Vercel env vars / robot NVS (write-only over USB); never logged | tests |

**Baseline.** The last commit before this phase is `132ab60` (firmware/gateway 0.6.0) on
`claude/vigilant-gauss-lvs43y`. That branch is also what Vercel deploys to production, and this
development session may push only to it. To keep a named baseline, run on your laptop:

```bash
git tag baseline-0.6.0 132ab60 && git push origin baseline-0.6.0
```

Then consider pointing Vercel's production branch at a separate, protected branch so development
pushes no longer deploy automatically.

---

## 2. GPIO audit (nothing was silently changed)

`firmware/include/board_pins.h` is the single source of truth. Your proposal compared with it:

| Function | Existing firmware | Your proposal | Verdict |
|---|---|---|---|
| OLED SDA / SCL | GPIO8 / GPIO9, 400 kHz | 8 / 9 | ✅ same |
| VL53L0X | same I2C bus, 0x29; XSHUT reserved on GPIO14 | 8 / 9, 0x29 | ✅ same. Now **used** by 0.7.0. XSHUT is not driven (the breakout's pull-up keeps it on) |
| INMP441 SCK / WS / SD | 5 / 6 / 7 | 5 / 6 / 7 | ✅ same |
| MAX98357A BCLK / LRC / DIN | 15 / 16 / 17 | 15 / 16 / 17 | ✅ same |
| MAX98357A SD | firmware drives GPIO18 HIGH while playing | not connected | ⚠️ works: unconnected SD is held on by the breakout (mono L+R/2 mix); driving the unconnected GPIO18 is harmless. Wire it later for a silent standby |
| Mute button | GPIO4, pull-up | GPIO4 | ✅ same |
| **Motors (DRV8833)** | **GPIO39 / 40 / 41 / 42** (planned) | **GPIO10 / 11 / 12 / 13** | ❌ **conflict**, see below |
| **Servo (MG90S)** | **GPIO21** (planned) | **GPIO47** | ⚠️ both free, see below |
| ESP32-CAM link | UART GPIO1 / 2 (planned) | — | unchanged |

**Why GPIO10–13 should not take the motors.** They are the ESP32-S3's default FSPI pins, which
the plan reserves for the SPI bus: today the MicroSD card, and later the 3.5" ILI9488 TFT. A
480×320 TFT needs the fastest SPI path, and the TFT and SD card share it.

**Recommendation:**
- Motors on **39/40/41/42**. They are free on an N16R8 as long as no external JTAG probe is used; the board's USB-JTAG is internal.
- Servo on **21**.
- Keep 10–13 for SPI.
- Use **GPIO47** for the TFT's DC line.

GPIO47 sits in the flash-voltage domain. That is 3.3 V on N16R8 (3.3 V flash), but it would be
1.8 V on the "V" module variants, so measure it once before relying on it.

**Decided 2026-11-29:** motors IN1-IN4 = GPIO39/40/41/42, servo = GPIO21 (your approval).
Verified against the ESP32-S3 datasheet: not flash/PSRAM/USB/strapping pins; GPIO10-13 stay free for
the SPI display. **JTAG finding:** GPIO39 (MTCK) has an internal weak pull-up from reset until the
firmware sets it (also during flashing) — a 4.7 kΩ pull-down to GND on GPIO39 is required when the
DRV8833 is wired. Every firmware now drives all five pins LOW first thing in `setup()`
(`board_safety.h`), and a compile-time check rejects shared, reserved or SPI pins.

**Future ILI9488 TFT (proposal, pending your decision):**
- CS 10, MOSI 11, SCK 12, DC 47
- RST to EN (or GPIO48 if your board's RGB LED is on GPIO38)
- Backlight to 3V3
- MISO 13 for the SD card only (ILI9488 modules often misbehave on a shared MISO)
- SD CS moves to GPIO14 if XSHUT stays unused

**Electrical rules for movement (from your requirements, repeated because they matter):**
- TT motors and the servo never take power from the laptop-powered ESP32 header.
- Use a separate motor battery or 5 V servo regulator, with a common ground to the ESP32.
- Fit a bulk capacitor (≥ 470 µF) at the DRV8833 VM pin and a physical motor-power switch.
- Recommended: one extra GPIO to the DRV8833 `nSLEEP` (held LOW by a 10 kΩ resistor). It gives a hardware kill line that defaults to "off".
- DRV8833 limits are about 1.5 A RMS and 2 A peak per channel; a TT motor stalls around 0.8–1 A at 6 V.
- An MG90S servo stalls around 0.7 A at 5 V.

---

## 3. Xbox Wireless Controller (model 1708) over Bluetooth LE

- The ESP32-S3 has **no Bluetooth Classic**. The 1708 controller speaks BLE only after a controller firmware update (5.x, via the Xbox Accessories app on Windows or an Xbox). Do that before any pairing test.
- **Bluepad32** supports Xbox BLE gamepads and several controllers on the ESP32-S3. Its Arduino use, however, needs Bluepad32's own Arduino core build or an ESP-IDF project. That would replace the pinned core 2.0.17 that the working audio, Wi-Fi and TLS code was verified with. **Not adopted now.**
- **NimBLE-Arduino on the existing core** is the plan, with a small HID-over-GATT client for the Xbox report.
  - It keeps the framework.
  - NimBLE needs much less RAM than Bluedroid.
  - It supports several connections, so two controllers are possible.
  - To verify in Phase 2: which NimBLE-Arduino version builds on core 2.0.17, Wi-Fi/BLE coexistence while audio streams, latency, and pairing/reconnection.
- **Freshness.** Xbox controllers send a report when something changes. The BLE task re-submits the last state at 50 Hz while the link is up. Losing the link triggers the disconnect handler, which stops the motors.
- **Phase 2 deliverable:** a separate `xbox_diag` firmware environment (the robot firmware stays untouched). It will pair, print raw and decoded reports, and show a Controller Diagnostic screen. It will be merged into the robot firmware only after it is verified on your board.

The portable half is **done and unit-tested in 0.7.0** (`gamepad.h`):
- normalised state, dead zones, trigger hysteresis, button edges
- per-mode configurable mapping, following your table (B = e-stop while driving, back elsewhere; LB/RB = faces; X = mute; Y = camera; Menu / View)
- two player slots: a controller keeps its number on reconnect, and player 2 is never promoted to driver automatically

---

## 4. Runtime architecture

| Path | Today | Target |
|---|---|---|
| Motor safety + motion | Arduino loop (core 1), every iteration, never waits | stays in the loop at ≥ 50 Hz; hardware PWM output added in Phase 4 |
| Distance sensor | loop: non-blocking poll every 10 ms, continuous ranging | same |
| Display (OLED) | loop, ~30 fps | same; TFT later via the same painter (`face_canvas` Surface) |
| Audio capture / VAD | loop, I2S DMA | same |
| AI requests + audio download | dedicated network task (core 0) | same |
| Bluetooth controllers | — | NimBLE host task (core 0) → queue → loop |
| Games | — | a mode inside the loop: fixed-step `tick()`, no delays |

A slow or missing gateway cannot block a stop: the network work runs in its own task, and
MotorSafety runs in the loop with a 250 ms command timeout. New FreeRTOS tasks will be added only
where measurements show a need. Heap, PSRAM, stack high-water marks, Wi-Fi/BLE disconnects and
watchdog resets will be logged in Phase 2 when BLE arrives.

## 5. Operating modes and who owns what

| Mode | Display | Mic / speaker | Motors | Controller input |
|---|---|---|---|---|
| AI Companion (Standby / Listening / Speaking) | face | conversation | locked unless Hybrid | menu, faces, mute |
| Controller / Manual driving (later) | face + small status | conversation allowed (Hybrid) | player 1 only, through MotorSafety | player 1 drives; B = e-stop |
| Single / multiplayer game | game screen | game sounds; conversation paused | **disabled** (GameLock) | players 1 and 2 |
| Hardware diagnostics | diagnostic screens | tests | simulated only | all inputs shown |

E-stop is accepted in every mode, from any controller, the console or (later) the app.

---

## 6. Motor safety (implemented in 0.7.0, outputs simulated)

`MotorSafety` (`robot_logic/src/motor_safety.*`) is the **only** path to the wheels. It is
independent of the gateway, and each rule below has a unit test:

| Rule | Status |
|---|---|
| Outputs off during firmware start-up | ✅ tested |
| Locked until physical motor control is explicitly authorized (`drive_auth`) | ✅ tested; authorization currently only enables the simulated outputs |
| Emergency stop: highest priority, any source, latched; needs an explicit clear plus a neutral stick | ✅ tested |
| Stop when a controller disconnects; neutral stick required after (re)connect | ✅ tested |
| Stop when no fresh command for 250 ms | ✅ tested (simulator: stopped ≈ 200 ms after the last command loop) |
| Dead zone, proportional speed, RT = more speed, LT = precision (wins), smooth acceleration with faster braking, rotate in place | ✅ tested |
| One driver at a time; controller 2 not allowed to drive | ✅ tested |
| Game mode disables motors | ✅ tested |
| Forward only while the distance monitor says Clear; stale, invalid, unknown or missing readings block forward (reversing and turning still allowed) | ✅ tested |
| Invalid input (NaN, out of range) refused and stops the owner | ✅ tested |

**Distance monitor** (`distance_monitor.*`):
- Median-of-3 filter.
- Obstacle below 150 mm, clear above 180 mm (hysteresis between).
- No reading for 250 ms = Stale.
- 5 errors in a row = Fault.
- "Nothing in range" counts as clear only after 3 readings in a row.
- Too close to measure counts as an obstacle.

**Known limit:** a very dark or angled surface can read as "nothing in range". The sensor alone is
not a guarantee; drive slowly near obstacles.

**Before physical motors (Phase 4), all of these must be true:**
1. You decide the motor and servo pins (section 2).
2. The external motor supply, DRV8833 current limits and common ground are verified with a multimeter.
3. The robot is on a stand, wheels off the ground.
4. A firmware build that actually drives PWM has been compiled and reviewed.
5. Authorization is persisted in NVS **and** confirmed at power-up.

None of these steps is done.

## 7. Action registry (implemented in 0.7.0)

`action_registry.*` is the allowlist. Its actions:
- `capture_photo`, `analyze_camera_image`
- `open_game`, `exit_game`
- `change_expression`, `set_volume`
- `mute_microphone`, `unmute_microphone`, `enter_standby`, `wake_up`
- `read_distance`, `enable_controller_pairing`
- `move_robot`, `stop_robot`, `wave_arm`, `dance`

How requests are handled:
- Arguments are typed and range-checked (e.g. `move_robot` direction ∈ forward/backward/left/right, duration clamped to 100–3000 ms).
- Unknown actions or extra arguments are rejected, so `{"name":"gpio_write","pin":10}` is refused.
- Every run returns **success / failure / unavailable / pending / rejected** with a code.

What 0.7.0 actually does with each action:

| Action | Result in 0.7.0 |
|---|---|
| `change_expression`, `mute_microphone`, `unmute_microphone`, `enter_standby`, `wake_up`, `stop_robot` | success |
| `set_volume` | success (unavailable without a speaker) |
| `read_distance` | success with the value; unavailable without the sensor; failure when the reading is stale |
| `move_robot` | **unavailable: motors_disabled** until authorized; then pending, running a timed move on the *simulated* outputs |
| `capture_photo`, `analyze_camera_image` | unavailable: no_camera |
| `open_game`, `exit_game` | unavailable: games_not_installed |
| `enable_controller_pairing` | unavailable: bluetooth_not_enabled |
| `wave_arm` | unavailable: servo_not_enabled |
| `dance` | unavailable: motors_disabled |

The USB console can run all of them, e.g. `action read_distance`.

**Phase 3 (voice → action):**
1. The gateway detects spoken commands in English and Egyptian Arabic deterministically, without the LLM. Examples: "move forward", "اتحرك لقدام", "صورني", "يلا نلعب", "how far am I?".
2. Its reply carries an `action` object.
3. The robot sends its capabilities with each request, so the spoken reply never claims something the robot cannot do ("My wheels are switched off for now").
4. The robot runs the action through this registry and reports the result.

## 8. Mini-games (later phases)

- **Engine:** a `Game` interface with `begin`, fixed-step `tick(dt)`, `input(player, edges, state)` and `render(canvas)`, plus a shared menu, pause, restart, exit, scores, game-over screen and difficulty.
- **Rendering:** through a display-independent canvas (the same `Surface` approach as the face), so the 128×64 SH1106 is first and the ILI9488 later. Sounds are short tones on the existing speaker.
- **Order:** Snake, Pong (1P/2P), XO, then Breakout, Blocks, Reaction, Simon, RPS, then Chess, Checkers, Connect Four, Snake Battle, Tanks, Memory.
- **Motors:** entering a game calls `MotorSafety::setGameMode(true)`.
- **Chess:** an own compact engine.
  - 0x88 board, legal moves with check detection, castling, en passant, promotion.
  - Checkmate, stalemate, 50-move rule, threefold repetition, insufficient material; history and clocks.
  - Alpha-beta search with depth/time limits for difficulty.
  - Verified with **perft** move counts against published values.
  - The LLM may explain moves, never decide them.

## 9. Arabic speech — what was found and what changed

**What was checked:** the gateway sends Arabic text to Groq's Arabic Orpheus model with a valid
voice. Groq's documentation lists the model `canopylabs/orpheus-arabic-saudi` with voices
abdullah, fahad, sultan, lulwa, noura and aisha, a 200-character input limit and WAV output.
Arabic audio tickets carry the full text. The code path is correct, so the refusal must be
happening at Groq.

**Most likely causes, in order:**
1. The Arabic model's **terms have not been accepted** in the Groq console. This is separate from the English model; the gateway reports it as `tts_terms_required`.
2. The **free speech quota** is used up (`tts_rate_limited`).
3. The **key** is refused (`tts_auth_failed`).

**New in 0.7.0:**
- **Voice check.** It tries each configured voice for the language, prints the provider's error code with the fix, and saves a WAV to listen to on the laptop:

  ```bash
  python tools/gateway_client.py --url https://robot-gateway.vercel.app --token rbt_... --speech-test ar
  ```

- **Per-language voices with fallback** (`TTS_PROVIDER_AR`, `TTS_FALLBACK_AR`, `TTS_FALLBACK_EN`). The default configuration is unchanged, so English keeps working exactly as before.
- **Optional Gemini voice** (`gemini`, key `GEMINI_API_KEY`). It requests **Egyptian Arabic** (`ar-EG`), while Orpheus Arabic is Saudi.
  - The request was written from Google's documentation and tested against a mocked API only. Its live behaviour, free-tier limits and data-use terms must be checked by you.
  - On free tiers, Google may use the text sent (the robot's reply, not the child's voice) to improve its products.

**Arabic speech is not marked as working** until you hear it from the robot's speaker.

**Result 2026-11-29 (after you accepted the Groq terms), from this session against your deployed
gateway (your device token injected by the session's network proxy; never seen or stored here):**

| Test | Result |
|---|---|
| `--speech-test ar` | `speaks: true` — Groq Orpheus Arabic, voice lulwa, 2.9 s of valid 24 kHz audio in ~1 s |
| Egyptian Arabic turns ("إزيك يا بيمو؟ عامل إيه النهارده؟", "احكيلي حاجة حلوة عن القطط", "انت روش أوي") | valid speech audio for every reply; Whisper read the first reply back word for word |
| English regression ("Why do cats purr?", "make a laughing face") | valid audio, unchanged |
| Arabic laughing line "ها ها ها! هذا وجهي الضاحك!" | **defect:** 11.6 s of babble (Whisper could not read it) — the Arabic voice loops on repeated syllables |

Fix (gateway 0.7.1, deployed with your approval): Arabic text is made speakable before it reaches
the voice (laugh runs dropped, stretched letters shortened; the OLED text is unchanged; English
untouched). Live re-check on the deployed 0.7.1 (reply audio transcribed back by the gateway's Whisper):

| Reply | Audio | Whisper heard |
|---|---|---|
| "ها ها ها! هذا وجهي الضاحك!" | 1.3 s (was 11.6 s of babble) | "هذا وجهه ضاحك" |
| "هه هه هه... هذا وجهي الشقي!" | 1.3 s | "هذا وجه الشقيق" |
| "واااه! هذا وجهي الباكي!" | 2.1 s | "واه هذا وجه الباكي" |
| "هي هي هي! توقف، هذا يدغدغني!" | 2.2 s | "توكف هذا يدغدغني" |
| "ها ها ها! ضحكتك تضحكني أيضا!" | 1.9 s | "ضحكتك تضحكني أيضا" |
| "آآه... هذا وجهي النعسان." | 2.3 s | "آه، هدو وچه انده سان" (the least clear one) |
| English "Ha ha ha! This is my laughing face!" | 4.7 s, unchanged | "This is my laughing face." |

Remaining: the voice speaks Saudi-dialect Arabic (Egyptian sentences are read in a Saudi accent);
Arabic from the robot's own speaker is still to be heard on the board.

## 10. Mobile app (prepared later, not first)

- Local Wi-Fi WebSocket.
- Robot discovery via mDNS.
- Pairing that gives the app its own token, stored on the robot and revocable.
- Every message authenticated.
- The app becomes `DriveSource::App`, under the same MotorSafety rules.
- E-stop is always accepted from an authenticated app.
- No unauthenticated motor endpoint, and no cloud service needed for local control.

---

## 11. Phased plan (each phase compiled, tested and reported separately)

| Phase | Content | Gate to pass |
|---|---|---|
| **1 (this)** | Audit, GPIO report, motor-safety core, distance monitor, controller mapping, action registry (all tested; outputs simulated); VL53L0X in diag and robot firmware; Arabic voice diagnosis + multilingual voices | builds + tests ✅; **your hardware run** (section 12) |
| **2 (built)** | `pad_diag` firmware: NimBLE 2.5.2 on the existing core, authorized pairing + bonding + reconnection, two controllers, decoded + raw reports, Controller Diagnostic screen, simulated driving with the real VL53L0X, heap/stack/BLE link statistics, Wi-Fi coexistence check; guided test `tools/controller_check.py` ([CONTROLLER_GUIDE.md](CONTROLLER_GUIDE.md)) | the 1708 pairs and all inputs read correctly on your board — **waiting for your run** |
| 3 | Controller in the robot firmware: menu skeleton, faces on LB/RB, mute on X, driving the **simulated** motors, e-stop on B; voice → action intents (EN + Egyptian AR) | inputs verified; conversation keeps working while "driving" |
| 4 | Physical motors + servo (PWM, DRV8833) after the power checklist in section 6 | wheels-off-the-ground tests, then floor tests |
| 5 | Game engine + Snake, Pong (1P/2P), XO | playable on the OLED with one controller |
| 6 | Two controllers, multiplayer | both controllers stable together |
| 7 | Remaining games, chess engine (perft-verified) | tests + play |
| 8 | Camera link, mobile WebSocket interface, ILI9488 TFT | per feature |

## 12. Phase 1 — what you can verify on your hardware now

Flashing is your decision. Nothing was flashed from here. With the board on USB:

```bash
python tools/verify_hardware.py
```

The verifier flashes the diag firmware, then the robot firmware 0.7.0, and adds these checks:

| Stage | New checks |
|---|---|
| Diag | the VL53L0X answers at 0x29 with model id `0xEE`, next to the OLED |
| Robot (6b) | the robot firmware finds the sensor; readings are fresh; your hand at about 8 cm reads as an obstacle and as clear again when removed; the face looks surprised when a hand comes close |
| Robot (6b), simulated motors | locked until authorized; neutral stick first; reverse gives proportional outputs; 250 ms timeout stop; forward allowed only with a clear path; e-stop latches; unavailable hardware answers honestly |

Console examples:

```bash
python tools/robot_console.py
```

Then type `distance`, `drive_auth on`, `drive 0 0.6 2`, `estop`, `estop off`,
`action read_distance`, `action move_robot direction=forward ms=800`. Motor values are printed as
`{"evt":"motors","sim":true,...}`. **No motor pin is driven.**

## 13. Phase 1 status at a glance

| Feature | Implemented | Simulated | Physically verified |
|---|---|---|---|
| Differential drive mixing, speed limits, smooth acceleration | ✅ | ✅ (host + simulator) | ⬜ (no motors connected; intentionally) |
| Motor safety manager (all rules in section 6) | ✅ | ✅ | ⬜ |
| VL53L0X driver + distance monitor + obstacle face | ✅ | ✅ (monitor) | ⬜ — run section 12 |
| Controller mapping, edges, dead zones, player slots | ✅ (portable part) | ✅ | ⬜ — needs BLE (Phase 2) |
| Action registry + USB console `action` | ✅ | ✅ | ⬜ |
| Arabic voice: diagnosis, per-language voices, optional Gemini | ✅ | ✅ (mocked APIs; local HTTP) | ⬜ — run the speech test, then listen to the robot |
| BLE pairing, games, chess, camera, servo, PWM motors, mobile app | ⬜ | ⬜ | ⬜ |
