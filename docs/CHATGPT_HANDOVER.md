# Handover prompt: the BMO educational robot (everything so far)

Paste everything below the line into a new ChatGPT chat. Upload the files listed at the end
(or the repository ZIP) in the same chat.

---

You are taking over an existing project: my ESP32-S3 educational robot, dressed as "BMO". Read
this whole brief and the attached files before answering. Several people and AI assistants have
built it; the code, docs and test history are in the attached repository.

## How to work with me
- I build and test on Windows with the **Arduino IDE** (screen sketches), **VS Code + PlatformIO**
  (the robot firmware) and **PowerShell**. I write in Egyptian Arabic or English. Answer in simple
  English with short, numbered steps.
- Always give **complete, copy-paste-ready code** (whole files, not fragments) and say exactly where
  to paste it and which settings to use.
- Separate **CONFIRMED** facts (tested on my hardware) from **ASSUMPTIONS**. Never claim something
  works unless it was tested.
- Ask before any **wiring change**, and explain why it is needed.

## Hard rules
- **Never erase the ESP32's flash.** "Erase All Flash Before Sketch Upload" stays **Disabled**,
  because the flash holds the robot's Wi-Fi, gateway URL and device token.
- **Motors and servo stay disabled.** Every sketch holds GPIO 39, 40, 41, 42 (motor driver), 21
  (servo) and 18 (amplifier enable) LOW at start-up.
- **Free plans only** (Vercel Hobby, Groq free plan). Nothing may upgrade a plan or switch to a paid
  provider by itself.
- **No API keys** in code, in chat, or on the robot. Provider keys live only in the gateway's
  environment variables on Vercel. The robot holds only its own revocable device token.
- **The AI never controls hardware directly.** The model's output is data that gets checked; actions
  go through allow-lists, and motion goes through motor safety.

## The project in one paragraph
A bilingual (Arabic/English) learning robot for children. An INMP441 microphone records the child.
The ESP32-S3 sends each utterance over HTTPS to a **cloud AI gateway** (Python FastAPI on Vercel).
The gateway runs speech-to-text, a safety check, a deterministic tutor (letters, counting, maths,
quizzes, stories) and a language model for open questions, then text-to-speech. The robot plays the
answer through a MAX98357A speaker and shows an animated BMO face. With no Wi-Fi it falls back to
offline learning cards.

## Repository and deployment
- GitHub: `gdarkstop-tech/ecu-repot-`, branch **`claude/vigilant-gauss-lvs43y`** (all work is
  there).
- Gateway: **https://robot-gateway.vercel.app** (Vercel Hobby). The Vercel project's Root Directory
  is `gateway`. Pushing the branch redeploys it.
- Layout:
  - `firmware/`: PlatformIO project for the ESP32-S3.
    - `src/app`: the robot firmware.
    - `src/diag`: board, flash, PSRAM and I2C diagnostics.
    - `src/pad_diag`: Xbox controller test.
    - `src/games`: arcade games on the OLED.
    - `src/tft_diag` and `src/hq_bench`: TFT tests.
    - `lib/robot_logic`: portable logic (state machine, VAD, conversation, gateway-reply parser,
      offline tutor, face model and painter, motor safety, gamepad).
    - `lib/robot_ui`: OLED screens.
    - `lib/robot_hw`: ESP32 drivers (OLED, I2S audio, Wi-Fi, NVS settings, HTTPS client, TFT).
    - `lib/robot_gfx`, `lib/robot_games`, `lib/robot_ble`: graphics, games, Bluetooth.
    - `test/`: host unit tests. `sim/`: host simulator.
  - `firmware/arduino_tests/`: stand-alone **Arduino IDE sketches** for the 3.5" screen (see the
    screen section).
  - `gateway/`: the AI gateway (FastAPI), `vercel.json`, `Dockerfile`, tests (`pytest`).
  - `tools/`: laptop tools (`robot_console.py` for provisioning and the console,
    `gateway_client.py` to test the gateway, `verify_hardware.py`, generators).
  - `docs/`: `ARCHITECTURE.md` (design + ADRs), `PROTOCOL.md` (USB console and gateway API),
    `WIRING.md`, `VERCEL_SETUP.md`, `FACE_DESIGN.md`, `GAMES.md`, `CONTROLLER_GUIDE.md`,
    `TFT_TEST.md` (full screen test log), `HARDWARE_VERIFICATION_REPORT.md`.

## Hardware and pins (ESP32-S3 N16R8; do not change pins without asking)

| Part | Pins |
|---|---|
| SH1106 1.3" OLED (I2C) | SDA **8**, SCL **9**, VCC 3V3 |
| VL53L0X distance sensor | Shares I2C 8/9 |
| Mute button | **GPIO4** to GND |
| INMP441 microphone (I2S) | SCK **5**, WS **6**, SD **7**, L/R to GND |
| MAX98357A amplifier (I2S) | BCLK **15**, LRC **16**, DIN **17**, SD (enable) **18**, VIN 5 V |
| DRV8833 motors | IN1–IN4 = **39, 40, 41, 42** (kept LOW, not driven) |
| MG90S servo | **21** (kept LOW) |
| 3.5" ILI9488 TFT | CS **47**, RESET **1**, DC **2**, SDI/MOSI **11**, SCK **12**, LED → 3V3, VCC → LM2596 OUT+ (~5 V), SDO not connected, touch pins not connected |
| microSD (planned) | CS **10**, shares 11/12/13 |

**Do not use:** GPIO 26–37 (flash/PSRAM), 19/20 (USB), 43/44 (UART0), 0/3/45/46 (strapping),
38/48 (RGB LED).

**Power:**
- The screen and other parts run from a battery through an **LM2596** buck converter (~4.7–5 V).
- The ESP32 runs from USB while developing.
- The ESP32 board's 5 V pin gives no power on this board.
- The screen does **not** start with VCC on 3V3.
- All grounds are joined at one spot on the breadboard's − rail.

**Arduino IDE settings:**
- Board: ESP32S3 Dev Module
- USB CDC On Boot: Disabled
- Flash: 16 MB, QIO 80 MHz
- PSRAM: **OPI PSRAM**
- Partition: Default 4MB with spiffs
- Erase All Flash: **Disabled**
- Upload speed: 115200
- Port: whatever COM port the board shows (COM3 on the current PC)
- Board package: esp32 **2.0.17**. Libraries: LovyanGFX **1.3.1** (TFT_eSPI 2.5.43 was also tried).

## The AI gateway (`gateway/`, version 0.7.2)

**Pipeline for one turn:** device-token auth → rate limit → speech-to-text → child-safety filter →
reactions → deterministic tutor → language model (only for open questions) → safety and
arithmetic checks → text shaped for the display (Arabic is pre-shaped) → text-to-speech.

**Endpoints:**

| Endpoint | Purpose |
|---|---|
| `POST /v1/turns` | 16 kHz PCM audio |
| `POST /v1/turns/text` | Text, for testing |
| `GET /v1/turns/{id}/audio` | Reply audio |
| `POST /v1/diag/speech` | Voice check |
| `GET /healthz` | Health and configuration, no secrets |

Details are in `docs/PROTOCOL.md`.

**Reply JSON:** `reply_text`, `display` (OLED text and content card), `emotion` (from an
allow-list), optional `emotion_ms` (≤ 10 s), `audio.path`, and `ctx`.
- `ctx` is a sealed conversation token: AES-256-GCM, key from `CONTEXT_SECRET`, 30-minute expiry.
  It holds the tutor state and the last 4 exchanges, so the gateway itself stays stateless.
- The robot sends `ctx` back in the `X-Robot-Context` header.

**Providers** are environment variables only, so no reflashing is needed:

| Variable | What it sets |
|---|---|
| `STT_PROVIDER` | Default `groq`: Whisper Large v3 Turbo |
| `LLM_PROVIDER` | Default `groq`, model `openai/gpt-oss-120b` via `GROQ_LLM_MODEL`, `GROQ_REASONING_EFFORT=low`. Alternatives: `anthropic` (needs credits) or `openai` |
| `TTS_PROVIDER` | `groq` Orpheus (`GROQ_TTS_VOICE_EN`, `GROQ_TTS_VOICE_AR`), `espeak` (free, robotic) or `mock`. Per-language chains: `TTS_PROVIDER_AR`, `TTS_FALLBACK_*` |
| `GROQ_TTS_MAX_CHUNKS` | Default 2. Orpheus allows ≤ 200 characters per request, and the free plan about 100 requests a day |
| `CONTEXT_SECRET` | The sealing key for `ctx`. Required on Vercel |
| `DEVICES_FILE` / `DEVICE_TOKEN_HASHES` | Registered robots. Only SHA-256 hashes of tokens are stored |
| Limits | `MAX_AUDIO_SECONDS=15`, `TURNS_PER_MINUTE=20`, `TURNS_PER_DAY=1500`. `LOG_TRANSCRIPTS=false` (children's speech is not logged) |

The full list is in `gateway/.env.example`. **The values live in Vercel → Project → Settings →
Environment Variables; never ask me to paste keys into chat.**

**Where to change the AI's behaviour:**

| What to change | Where |
|---|---|
| Personality and answer rules | `SYSTEM_PROMPT` in `gateway/robot_gateway/pipeline.py` (≤ 3 short sentences, child-safe, no markdown, spoken ≤ 40 words) |
| Allowed faces (emotions) | `ALLOWED_EMOTIONS` in `pipeline.py` |
| Instant reactions without the model ("make a laughing face", compliments, rude words, "I love you"; English, Arabic and Egyptian) | `gateway/robot_gateway/reactions.py` (fixed word lists → face + short line, `emotion_ms` 4000) |
| Learning modes, quizzes, drills, order rules | `gateway/robot_gateway/tutor/` (`engine.py`, `content.py`, `mathcheck.py`) |
| Child-safety filter (personal info, unsafe topics, distress) | `gateway/robot_gateway/safety.py` |
| Providers | `gateway/robot_gateway/providers/` and `config.py` |

**Tests:** `cd gateway && pip install -r requirements-dev.txt && python -m pytest -q`. There are
over 200 tests, with providers mocked. **Run them before every push.**

**Test the live gateway** like the robot does:

```
python tools/gateway_client.py --url https://robot-gateway.vercel.app --token <device token> --text "what is 7 plus 5?"
```

## The robot firmware (PlatformIO, `firmware/`)
- **Builds:**
  - `pio run -e robot -t upload`: the robot.
  - `diag`, `pad_diag`, `games`, `tft_diag`: tests.
  - `pio test -e native`: host unit tests.
- **Provisioning (Wi-Fi, gateway URL, device token):** `python tools/robot_console.py provision`.
  Settings are stored in NVS, never printed back.
- **Behaviour:**
  - Muted at boot; a short press on GPIO4 unmutes.
  - Hands-free listening with an energy VAD, half-duplex (the mic stops while speaking).
  - Face states: listening, thinking, speaking.
  - Offline cards when there is no Wi-Fi.
- **The face on the OLED** is BMO-style, with 31 expressions. It comes from a display-independent
  face model and painter (`lib/robot_logic/face_model`, `face_canvas`) that can also draw in colour.
  The gateway's `emotion` field picks the face.

## The 3.5" colour screen (ILI9488): where it stands
Full log: `docs/TFT_TEST.md`.

**CONFIRMED on the hardware:**
1. **The chip is an ILI9488** (ID `548066`).
2. **The white screen came from start-up timing.**
   - The datasheet forbids Sleep Out within 120 ms of RESET; LovyanGFX 1.3.1 waits only 64 ms.
   - Fix: a `Panel_ILI9488_Timed` subclass waits 150 ms before the start-up list and wakes the
     screen a second time after it.
3. **Orientation and colour:** rotation 3 (MADCTL `0xB8`, BGR) is upright. Over SPI the ILI9488
   accepts **only 18-bit colour (3 bytes per pixel)**; the datasheet marks the other formats
   "Reserved".
4. **The full static face works** at SPI 1 MHz, mode 0, **DMA off**: `Robot_Face_LGFX` 6.0.
5. **Bits get corrupted on the wires.**
   - At 10 MHz the screen fails at once.
   - At 1 MHz, over a long time, one-pixel lines and pieces drawn in the wrong place build up.
     A video shows the drawing-window coordinates being corrupted.
   - Two libraries (LovyanGFX, TFT_eSPI) and several drawing methods all show it, so the cause is
     **electrical**.
   - Likely causes (ASSUMPTION): long jumper wires looping together over a breadboard (SCK crosstalk
     into DC/CS), and noise from the LM2596.
   - The screen cannot run on 3V3, and the board's 5 V pin is dead.

**The current best sketch is `firmware/arduino_tests/Robot_Face_Flat/Robot_Face_Flat.ino`
(version 1.5).** It draws a flat-colour animated face (mint, black, white, pink).
- **Behaviour:** blinks, glances, happy, surprised, sad, wink and sleep.
- **Serial commands:** `b w h s d z n`, `4 6 8 2 5` (look), `f` (repaint), `x` (restart),
  `speed N`, `drive N`. The BOOT button pokes it.
- **Robustness:**
  - It sends only the pixels that change, as single-colour runs (`fillRect`).
  - Each run gets its own drawing window, sent **twice** after a chip-select pulse.
  - A 4-row band is repainted every 300 ms.
  - All ILI9488 settings are re-sent every 2 s.
  - The screen fully restarts every 2 minutes (a ~4 s pause).
- **Status:** 1.5 had not yet been tested over a long run when this brief was written.

**Next hardware steps (ask me first):**
1. Shorten the 5 signal wires to under 10 cm, and keep SCK apart with a GND wire beside it.
2. Put a 100–470 µF capacitor across the screen's VCC and GND (on the breadboard rails, + to the
   LM2596 rail only).
3. Join all grounds at one spot.
4. Keep the LM2596 away from the signal wires.
5. Try a 47–100 Ω resistor in SCK.
6. Then raise the SPI speed step by step.

## What I want next
1. **Make the colour face run for a long time without lines.** Hardware steps above, then test 1.5.
2. **Make the face react to what I say, using the AI:** a nice thing makes it laugh, a mean thing
   makes it upset.
   - The gateway already returns `emotion` and has `reactions.py`.
   - The plan: move the working TFT face into the PlatformIO robot firmware (`hw_tft` + the face
     painter, a colour `Surface`) and drive it from the gateway's `emotion`.
   - Keep the half-duplex mic and the safety rules.
3. **Older open tasks** (start only when I ask):
   - 8 more games.
   - Gateway 0.7.3: Retry-After on 429 responses, pausing the voice after a TTS 429, a cache for
     preview audio.
   - Firmware conversation fixes: push-to-talk, cooldown and mic warm-up, an honest
     `audio_failed`, rate-limit waits.
   - Firmware network and audio fixes: a full-answer buffer in PSRAM, an exact audio outcome.
   - An original adventure game.

---

## Files to upload with this prompt
- `CHATGPT_HANDOVER.md` (this file)
- The whole repository as a ZIP, if your ChatGPT plan can read ZIP files
- Or these files one by one:
  - `ARCHITECTURE.md`, `PROTOCOL.md`, `WIRING.md`, `TFT_TEST.md`
  - `Robot_Face_Flat.ino` (current best), `Robot_Face_LGFX.ino` (the working static face)
  - `pipeline.py`, `reactions.py`, `config.py`, `.env.example` (from the gateway)
