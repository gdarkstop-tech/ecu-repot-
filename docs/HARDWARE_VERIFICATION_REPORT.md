# Hardware verification report — current status

**Date:** 2026-11-29 · **Firmware:** robot 0.7.1, pad_diag 0.8.0 · **Gateway:** 0.7.1 (deployed)

> **The physical ESP32-S3 has not been flashed or tested yet.** This work was done in a cloud
> development container that has no access to the laptop's USB ports (no Remote Control folder was
> available). Everything below is marked by how it was verified. The hardware checks run with one
> command on the laptop — `python tools/verify_hardware.py` — which writes a dated report from
> what it observes, in `reports/`.

Legend: ✅ verified · 🟡 verified without the physical robot (build, unit test, simulator, local server) · ⬜ not tested yet

## Requested report items

| Item | Status | Evidence / next step |
|---|---|---|
| Detected board | ⬜ | Run `verify_hardware.py` (uses esptool `flash_id` + diag firmware) |
| COM port | ⬜ | Auto-detected by USB VID:PID (303A native, CP210x, CH34x) on the laptop |
| Flash / PSRAM configuration | 🟡 | Build configured for 16 MB QIO flash + 8 MB OPI PSRAM (`qio_opi`); image header reads 16 MB. Runtime size + PSRAM read/write test run on the board via the diag firmware |
| Build result | ✅ | `diag`: SUCCESS, 319 KB (4.9% of 6.25 MB app partition). `robot`: SUCCESS, 1.13 MB (17.3%), 94 KB static RAM (28.8%). No warnings in project code |
| Flash result | ⬜ | Not possible from the cloud container |
| OLED detection | ⬜ | Diag firmware scans I2C (GPIO8/9), checks pull-ups, inits SH1106, asks you to confirm the test pattern |
| Working animations | 🟡 | BMO face (firmware 0.6.0): 31 faces + learning cards + Arabic text rendered on the host by the firmware's own painter — SH1106 frames through the real U8g2 library (`docs/media/faces.png`, GIFs) and colour previews (`faces_color.png`, `*_color.gif`). Worst face draws in 19 µs on the PC (estimated ~1 ms on the ESP32-S3, **not measured on the board**). Not yet seen on the physical OLED. The SH1106 is one-colour: the green look needs a mint film or a colour TFT (docs/FACE_DESIGN.md) |
| Laptop communication | 🟡 | 22/22 checks pass against the host simulator (same `robot_logic` code): protocol robustness, mute rules, transitions, recovery, 33-step selftest, and (0.7.0) the motor-safety sequence over the console: locked until authorized, neutral first, reverse outputs, 250 ms timeout stop (~200 ms observed), forward refused without a distance reading, e-stop latch, honest `unavailable` actions |
| AI mode tested | 🟡 | Gateway in keyless mode (mock STT + deterministic tutor + eSpeak NG voice) ran under uvicorn and answered real HTTP requests from the robot-imitating client. Claude provider tested against a mock HTTP transport (request shape, refusal, errors) — no API key used. OpenAI-compatible providers not exercised |
| Features not yet tested | ⬜ | Everything on physical hardware; the full list follows |
| Missing physical connections | — | Per your note, only the OLED is assumed connected. Mic, speaker, button, camera, sensors and motors are not assumed |

## Verified in this session (🟡/✅)

| Area | Result |
|---|---|
| Firmware unit tests (host) | **114/114 pass** (`pio test -e native`): 0.6.0 added the portable face painter (3: BMO idle face has dot eyes + lip/mouth/teeth/tongue in order and symmetric; all 31 faces paint inside the screen at scale 1 and 3; tones map to BMO's colours and to SH1106 pixels), talking in the reply's mood, scared tremble / laughing bob bounds, reply mood held for `emotion_ms` and cleared when the child talks, `emotion_ms` parsing bounds, 11 new reply emotions, and the real gateway's reaction replies; 0.5.0: face model, speaker-mode text policy, offline face; earlier: firmware↔gateway contract, HTTP body decoder, reading mode, speech-failure → text fallback |
| Groq (mocked API) | **28 tests** with a mocked Groq API (httpx MockTransport): gpt-oss request shape (`include_reasoning:false`, `reasoning_effort:low`), English/Arabic open questions reaching the model with memory, tutor/safety answering without calling Groq, 429 retry policy, error mapping, safe logs (no key/text/org id), Orpheus pieces ≤ 200 chars, WAV formats → 24 kHz mono s16 with −1 dBFS peak, streamed audio from another instance, 429 on the audio fetch. **Not live**: no Groq key was used in this session |
| Groq endpoint reachability | Real `api.groq.com` chat and speech endpoints called with a deliberately fake key: both answered `401 invalid_api_key`, mapped to `llm_auth_failed` / `tts_auth_failed`; the fake key never appeared in logs. Proves URLs and error format only — not answers or audio |
| Gateway tests | **215/215 pass** (0.6.0 added 98 reaction tests: faces on command in English and Arabic/Egyptian, rude words, self-talk, compliments, laughter, tickles, "boo", boredom, 22 ordinary requests that must NOT react, safety before reactions, practice items kept, no model call; 0.5.0: 8 practice-drill tests; plus Groq (mocked), auth, limits, math, tutor, safety, LLM cleaning, serverless) |
| Contract | The firmware's own C++ parser reads 17 real gateway replies (EN/AR math, alphabet, story, vocab, EN/AR reactions, ignore, demo, text-only, and Vercel-mode replies with conversation tokens and a sealed audio ticket) and rejects hostile ones (foreign audio URL, path traversal, bad format/rate, unknown emotion, invalid UTF-8, header-injecting or oversized context tokens) |
| Vercel compatibility | Vercel CLI 65.16.0 `vercel build` of `gateway/` (local, no account): detects `index.py`, runtime `python3.12`, bundle ≈ 40 MB (limit 500 MB); with preset "Other" no function is built, so `vercel.json` pins `fastapi`. All dependencies have Linux x86_64 wheels for Python 3.12/3.13/3.14. Clean Python 3.12 install: 90 MB, entrypoint import 0.3 s. Two separate gateway processes sharing only `CONTEXT_SECRET`: a math lesson continued correctly while alternating between them; audio made on one was fetched from the other; tampered/foreign/expired/other-key tokens start fresh; the entrypoint writes no files (audit hook). **Not done: a live Vercel deployment and real Claude/Groq calls** (no account or keys here; vercel.com is not reachable from this session) |
| Gateway over real HTTP | Arabic `6 × 7` → `42` with shaped subtitle + 4.9 s of speech audio; demo audio turn honest; wrong token → 401; device token absent from server log |
| Docker image | Dockerfile written; **build not verified** (this sandbox's build containers have no DNS) |

## Added in 0.7.0 (controller / movement expansion, Phase 1 — docs/BMO_EXPANSION_PLAN.md)

| Area | Result |
|---|---|
| Firmware unit tests | **138/138 pass**: 21 new for differential drive (mixing, proportional speed, RT/LT limits, smooth acceleration, rotate in place), the distance monitor (median filter, 15/18 cm hysteresis, stale/fault/unknown never clear, "nothing in range" confirmation), MotorSafety (init lock, authorization, neutral-before-drive, 250 ms timeout, disconnect, latched e-stop from any source, one driver, player 2 never drives, game lock, obstacle blocks forward only, invalid input), controller mapping (edges, trigger hysteresis, per-mode defaults, reconfiguration, e-stop first, player slots) and the action registry (strict parsing, explicit results); 3 robot-level tests through the USB protocol |
| Motor outputs | **Simulated only.** No firmware in the repository drives a motor or servo pin |
| VL53L0X | Driver compiled into `robot` (non-blocking, shared I2C); diag reads the model id. **Not run on hardware yet** |
| GPIO | Audit in the plan §2: the proposed motor pins GPIO10-13 conflict with the SPI bus reserved for the TFT/SD card; nothing was changed, decision pending |
| Arabic voice | Gateway path checked: correct model, voice, input size and tickets. New `/v1/diag/speech` voice check (tested with mocked Groq/Gemini APIs and over real HTTP against a local gateway with eSpeak: Arabic WAV produced), per-language voices with fallback, optional Gemini Egyptian-Arabic voice. **Arabic speech from the robot is NOT verified** |
| Gateway tests | **225/225 pass** (10 new voice tests) |

## Added in Phase 2 (controller test firmware, pins, Arabic voice)

| Area | Result | How verified |
|---|---|---|
| Firmware unit tests | **150/150 pass**: 11 new for the Xbox BLE report decoder (sticks, 10-bit triggers, D-pad hat, all buttons, report-id prefix, the 1708's separate Xbox-button report, garbage) and PadHub (authorized pairing, reconnect keeps the player number, third controller refused, player 2 never drives, any player's B stops, holding A clears, disconnect/silence stop, link stats); 1 new lock on the approved face design | host (`pio test -e native`) |
| Builds | `diag` 319 KB; `robot` 0.7.1 1.13 MB, 94 KB static RAM; **`pad_diag` 1.13 MB, 57 KB static RAM** (NimBLE-Arduino 2.5.2 on the same Arduino core 2.0.17) | ESP32-S3 compile, no warnings in project code |
| Pins | Motors IN1-IN4 = GPIO39-42, servo = GPIO21; compile-time check (no shared / reserved / SPI pins; negative-tested); all five held LOW from the first line of every firmware. **GPIO39 needs a 4.7 kΩ pull-down when the DRV8833 is wired** (internal pull-up at reset, datasheet) | datasheet + build |
| Controller | `pad_diag`: pairing, bonding, reconnection, two controllers, OLED screen, simulated driving with the VL53L0X, Wi-Fi coexistence check. **Not run on the board yet** — `python tools/controller_check.py --flash` | build; screens rendered in the simulator (`docs/media/pad_diag.png`) |
| Arabic voice (deployed gateway) | `speaks: true` (Groq Orpheus Arabic, lulwa); Egyptian-Arabic and English turns all returned valid 24 kHz speech; Whisper read an Arabic reply back word for word. Defect found: the Arabic laughing line ("ها ها ها!") babbled for 11.6 s — **fixed in gateway 0.7.1 (deployed with approval)**: the six affected lines now give 1.3–2.3 s of speech that Whisper reads back; English unchanged | live HTTPS against your gateway, audio analysed + transcribed back |
| Arabic from the robot's speaker | ⬜ not yet heard — new verifier item asks it (`verify_hardware.py --audio`) | needs your board |

## Hardware checklist (run on the laptop)

Each line is produced by `tools/verify_hardware.py` unless marked *manual*.

**Phase 1 — board + OLED**
- [ ] USB port detected, esptool reads chip = ESP32-S3, flash 16 MB, PSRAM 8 MB
- [ ] Diag firmware: serial output, flash JEDEC 16 MB, PSRAM test pass, I2C finds 0x3C/0x3D, SH1106 init
- [ ] Diag test pattern visible with no edge shift (operator)
- [ ] Robot firmware: hello, ping RTT, muted at startup, protocol robustness, transitions, recovery
- [ ] BMO faces animate smoothly on a light screen (self-test, 33 steps); Arabic glyph visible (operator)
- [ ] Diag: VL53L0X at 0x29 with model id 0xEE next to the OLED
- [ ] Robot: distance sensor found, fresh readings; hand at ~8 cm = obstacle, clear when removed; surprised face (operator)
- [ ] Robot: simulated motor-safety sequence (same checks as the simulator) passes on the board

**Phase 2b — Xbox controller (`python tools/controller_check.py --flash`, docs/CONTROLLER_GUIDE.md)**
- [ ] Controller firmware updated (Xbox Accessories) — required for Bluetooth LE
- [ ] pad_diag boots: OLED + VL53L0X found, motor/servo pins held LOW
- [ ] Pairs only with the pairing window open; bonds; all 17 buttons, sticks, triggers decoded
- [ ] Report rate ≥ 30/s; longest gap; reports continue while a stick is held still
- [ ] Simulated driving: locked → neutral → forward (clear path) → blocked by a hand → B stops → hold A clears
- [ ] Controller off → stop; on again → reconnects by itself
- [ ] (`--two`) second controller = player 2, never drives, its B stops
- [ ] (`--wifi`) gateway checks over Wi-Fi while the controller is used; BLE gaps with Wi-Fi on

**Phase 2 — audio (`--audio`, after wiring)**
- [ ] INMP441 returns real samples; speech ≥ 6 dB above silence
- [ ] Speaker tone heard (operator); mic→speaker loopback heard (operator)

**Phase 3 — network + AI**
- [ ] Voice check: `gateway_client.py --speech-test ar` → `speaks: true` (fix per docs/VERCEL_SETUP.md Part H otherwise); `--speech-test en` still `true`
- [ ] Arabic answer heard from the robot's speaker (`verify_hardware.py --audio` now asks an Arabic question) — only this marks Arabic TTS as working
- [ ] Vercel deployment: `/healthz` shows `"ok":true`, `"version":"0.6.0"`, `"llm":"groq"`, `"llm_model":"openai/gpt-oss-120b"`, `"devices":1`, `"context_key":"CONTEXT_SECRET"` (*manual*, docs/VERCEL_SETUP.md Part G)
- [ ] Laptop client against Vercel: "Why do cats purr?" → `"source":"llm"` (Groq), Arabic question answered in Arabic, two-turn math remembered (*manual*, Part D)
- [ ] Voice: `gateway_client.py` without `--no-speaker` saves `reply.wav` at 24 kHz that sounds right; robot with `speaker on` speaks the answer at `volume 70`; after the daily voice quota the robot shows the answer as text (*manual*)
- [ ] Wi-Fi connects (2.4 GHz); gateway text turn produces reply → spoken or scrolled on the OLED; `status` shows `"memory":true` after the first answer
- [ ] Reactions (needs gateway 0.6.0 deployed): "make a laughing face" → talks with laughing eyes, then the laughing face for ~4 s; "يا غبي" → grumpy face; "I love you" → heart eyes; talking again brings the listening face back at once (*manual*)

**Phase 4 — standalone (manual, laptop disconnected)** — see README section 7
- [ ] Power bank only: boot, unmute, ask a question by voice, hear the answer, robot listens again
- [ ] Arabic voice conversation
- [ ] Robot does not answer its own voice
- [ ] Wi-Fi off → offline cards; Wi-Fi back → conversations resume

**The voice AI requirement is not complete until the Phase 4 items pass on the physical robot.**
