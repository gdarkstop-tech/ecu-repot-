# BMO V19: audit of V18.1, what changed, and how to test it

V19 is the unified Arduino firmware in `firmware/arduino/BMO/` (and the camera sketch in
`firmware/arduino/BMO_Camera/`). It started from the V18.1 ZIP (committed unchanged as the
baseline, so `git diff` shows every change).

## Status: what is verified and what is not

| Check | Result |
|---|---|
| Compiles: Arduino ESP32 core **4.0.0**, ESP32S3 Dev Module, 16 MB, OPI PSRAM, partition "16M Flash (3MB APP/9.9MB FATFS)", LovyanGFX 1.3.1, NimBLE-Arduino 2.6.0, ArduinoJson 7.4.3, Adafruit_VL53L0X 1.2.5, U8g2 2.36.19 (arduino-cli 1.3.1, all warnings on: none from BMO code) | ✅ V21.2: 1,613,503 B flash (51 %), 71,152 B RAM |
| Camera sketch compiles for "AI Thinker ESP32-CAM" (core 4.0.0) | ✅ V21.0: 443,021 B (unchanged in V21.1 and V21.2) |
| Host unit tests: `tests/body_test.cpp` (reading reply bodies with a fake server: chunked pieces 7 s apart, never ~100 ms without a pause; 50 one-connection replies split at random places; it reports the old core reader as a busy-wait), `tests/game_draw_test.cpp cost` (what each game sends to the 1 MHz screen), `tests/handsfree_test.cpp` (hands-free listening with a fake microphone: quiet room, a click, speech, sounds), `tests/logic_test.cpp` (104 checks: words that set the face, voice commands, ctx rules, audio format, audio path, photo phrases, distance verdicts, drive mixing + obstacle rule, Xbox report, end-of-speech detector, line wrapping), XO Hard exhaustive, Connect Four, game drawing (10 games x 12 x 1,500 frames) | ✅ all pass |
| The gateway accepts V19's voice request (`audio/L16;rate=16000;channels=1` + `X-Robot-Lang`), checked live with a 2.4 s Arabic recording | ✅ HTTP 200, Arabic transcript and reply |
| The gateway's Arabic voice (`/v1/diag/speech`, and a real turn's audio: HTTP 200, `audio/L16;rate=24000`) | ✅ works today (voice "lulwa") |
| Runs on the robot (screen, buttons, audio, Wi-Fi, BLE, games, camera, motors) | Partly, as reported from the robot: Wi-Fi + `HEALTH`, English answers spoken, the controller, 4 in a Row and Ping Pong work; the camera takes whole photos and BMO reaches it. Still to test: Arabic voice, photo download (V19.8), hands-free listening (V20.0), XO, driving |

## V21.2: one connection per answer, faster Arabic voice, lighter games, SCREENSPEED

**"Voice failed: network connection refused" (English and Arabic).** BMO opened a second TLS
connection for each answer's voice, right after the one for the question. On the ESP32 a TLS
connection needs about 40 KB of internal memory in one piece, and the second one could not get it.
Now there is one connection per answer:

- **Gateway 0.9.0 (live):** a robot that sends `X-Robot-Audio: inline` gets the answer and its
  voice in the same reply (`docs/PROTOCOL.md`, "One connection per turn"). The text comes first, so
  BMO shows it at once, then the voice follows on the same connection. The voice pieces are now made
  in parallel. Measured live: Arabic text after 1.6 s, the whole voice by 4.2-5.2 s (before: text
  after ~2 s, then a second request taking 4-5 s for the voice). Older firmware also gets its voice
  faster (Arabic 2.8 s instead of 4-5 s).
- **Firmware:** asks for that reply, shows the text as soon as it arrives, reads the voice from the
  same connection, and falls back to the old two requests with an older gateway. A real reply
  captured from the live gateway is read correctly by the same code on a PC (17 s of Arabic voice).

**Games stuck on the screen.** The screen runs at 1 MHz on these wires, so every drawing costs:
~0.21 ms to open a drawing window, 24 us per pixel. `tests/game_draw_test.cpp cost` now measures what
each game sends per frame. Then:

| Game | Before (avg / worst 5 %) | V21.2 | What changed |
|---|---|---|---|
| Ping Pong | 81 / 77 ms | 16 / 22 ms | paddles: only the strip they moved by; a square ball |
| Breakout | 41 / 57 ms | 12 / 10 ms | the old ball is erased only where it was; plain paddle |
| Snake | 116 / 138 ms | 39 / 61 ms | square cells; empty squares are not painted at the start (-3 s) |
| Reversi | 151 / 573 ms | 20 / 79 ms | the cursor redraws only its ring; a flip redraws only the disc |
| Puzzle 15 | 347 / 352 ms | 61 / 68 ms | framed tiles instead of filled ones |
| Math Quiz | 411 / 841 ms | 136 / 308 ms | answers show by the colour of the frame and number, no refill |
| XO | 138 / 621 ms | 51 / 224 ms | a move draws only its letter; smaller message box |
| Chess | 94 / 202 ms | 34 / 154 ms | cursor ring and move dots only; board not under the background fill (-1.8 s at the start) |

Also everywhere: a text that changes ("Moves 12" -> "Moves 13") redraws only its changed letters
(`TextSlot.h`), the message box ("You win!") is as small as its text, cursor frames are 2 pixels.
Every game is still checked pixel by pixel against a full redraw (10 games x 12 x 1,500 frames).

Opening a game still takes ~4-5 s: the whole background is painted at 1 MHz. **`SCREENSPEED 2`**
(Serial) tries the screen at 2 MHz until the next restart (everything draws twice as fast); if the
picture stays right through a few games, `SCREENSPEED 2 SAVE` keeps it. Wrong colours, stripes or a
sideways picture: `SCREENSPEED 1 SAVE` goes back. 1 MHz stays the default because it is the speed
proven on this robot's wires.

Not tested on the robot yet. Test: ask three questions in English and three in Arabic; there should
be no "Voice failed", and Serial should say `AI voice: ... on the same connection`. Play Pong,
Snake and Puzzle 15. Then try `SCREENSPEED 2`.

## V21.1: no more restarts while talking, R3 restarts the screen, crash report

**What was wrong in V21.0:** the screen said `Restarted: watchdog (something hung)` each time you
talked. The gateway sent the reply voice in pieces (chunked transfer encoding), making the second
piece only after sending the first. While the ESP32 HTTP client waits for the next piece it
spins without a pause (`Stream::timedRead` in the Arduino core). The network task runs on core 0,
so core 0 never rested; when the second piece took 5 s, the task watchdog restarted the board.
Gateway 0.8.0 made answers longer (two voice pieces), so it happened on almost every answer.
The restarts also made BMO show "offline" then "online", and broke the controller connection.

- **Gateway 0.8.2 (live now, helps V21.0 too):** the voice is sent as one body with a
  `Content-Length`, never chunked. BMO plays the voice only once all of it has arrived, so this
  costs no time. Checked live: a 53-word answer, 812,144 bytes, `Content-Length` and no
  `Transfer-Encoding`, 3.0 s.
- **Firmware: BMO reads every reply itself** (`HttpBody.h`): every wait sleeps 2 ms, and a long
  download rests 1 ms every 100 ms. It reads `Content-Length`, chunked and until-closed bodies, so
  a gateway that streams again cannot restart BMO. `tests/body_test.cpp` checks it with a fake
  server (and shows the core's own reader busy-waiting).
- **Crash report:** after a crash or watchdog restart, BMO reads the crash record the system saves
  in the `coredump` part of the flash (only the system writes it). The screen says, for example,
  `Restarted: watchdog (something hung) (2x) in BMO-net, downloading the voice`. The Serial
  Monitor prints the reason, the task and the backtrace (`LAST CRASH: ...`): send me those lines.
  `STATUS` repeats it. After each network job, Serial prints how much of its stack was never used.
- **Controller R3 (click the right stick):** a quick press starts the screen again (for a
  frozen, white or striped picture). **Hold R3 for 3 s:** BMO restarts completely, like the reset
  button (wheels, sound and microphone stop first; settings are kept). It works on every page,
  also while BMO talks. R3 and not L3: the left stick drives and moves in menus, so it gets clicked
  by accident far more often. Serial `RESTART` does the same as holding R3.
- Talking right after power-on, before Wi-Fi has connected, now says "Connecting to Wi-Fi... say it
  again in a moment" instead of an offline answer.

Not tested on the robot yet. Test: say "tell me how volcanoes work" three times; BMO should answer
each time with no `Restarted:` message. Press R3 once (screen redraws), then hold R3 3 s (BMO
restarts and says `last restart: software restart`, not a crash).

## V21.0: smarter AI, moving mouth, 10 games, photo gallery, offline answers

Asked on the robot (all checked on a PC and compiled; not yet tested on the robot):

- **Smarter answers (gateway 0.8.1, live).** The AI spoke to a 6-year-old in three short
  sentences, so answers were right but vague. Now it answers directly with real facts (names,
  numbers, dates, how and why) in two to five sentences, at medium reasoning effort (more correct;
  answers take ~1–2 s instead of ~0.5–1 s). Checked live: Einstein, volcanoes, the pyramids
  (Khufu), the Nile.
- **The face fits what you say.** The AI chose no emotion (always "happy"); it now starts each
  answer with a mood. BMO also reads your words itself (English, Arabic, Egyptian): sad, sick, lost
  → sad; a surprise → surprised; nice things → happy; "I love you" → love; rude words → angry;
  fear → scared; jokes → laughing. Whole words only ("information" does not contain "died").
- **The mouth moves while BMO speaks** (with the loudness of the voice), in the mood's face; while
  it thinks, a **thought cloud** grows from its head. The speaker's buffer is filled before each
  small mouth drawing (~40 ms), so the sound never runs dry.
- **Faster:** the answer's text and face appear as soon as the AI replies (the voice follows),
  speech ends after 1.0 s of quiet (was 1.2 s) and the quiet end is trimmed before upload.
- **Voice commands** (no waiting for an answer): "play chess", "العب شطرنج", "open the memory game",
  "I'm bored, open a game" / "أنا زهقان، افتح لي لعبة" (BMO picks one), "show my photos", "play the
  secret photo" / "شغّل الصورة السرية" (your own photo, built into BMO from an image you give; kept
  out of git in `SecretPhoto.h`).
- **10 games:** XO, 4 in a Row, Ping Pong, **Chess** (real piece shapes, castling, en passant,
  promotion; BMO looks 1, 2 or 4 moves ahead), **Reversi**, **Snake**, **Breakout**, **Memory**,
  **Puzzle 15**, **Math Quiz** (works without internet). Every game redraws only what changed; the
  drawing test plays each 12 x 1,500 frames and compares with a full redraw pixel by pixel.
  A new round no longer fills the whole screen (about 4 s at 1 MHz).
- **XO froze when the controller's View button (two squares) was pressed:** it paused the game
  ("Paused - Menu to resume"). Turn-based games never pause now; Ping Pong, Snake and Breakout
  pause with View / Menu / Stop and continue with A.
- **Photos:** BMO asks the camera for the rest of a photo that stopped half way (camera V21:
  `/photo?from=N`, up to 6 tries) and **saves every photo** on its own flash (the FAT part of the
  partition scheme; the newest 60 are kept). Camera page: A takes one, Left/Right browse, X deletes.
- **Voice download fix (V20.1):** the reply's memory is freed before the voice download, which is
  tried twice; the Serial Monitor shows the TLS error and free RAM if it still fails.
- **Offline:** without internet BMO cannot understand words (speech recognition runs on the AI
  server), but it still hears you and answers with a face, a "beep-boop" robot voice and a line of
  text (English or Arabic). After a network failure it answers this way for a minute. Games, the
  Math Quiz and the camera (home Wi-Fi) work offline.
- **Not possible on this hardware:** playing videos or websites on the screen (one full screen takes
  3.7 s at the stable 1 MHz, and the ESP32 cannot decode web video).

## V20.0: hands-free: BMO listens by itself, Talk = mute

Asked on the robot: "start unmuted, the button makes it muted, and use the AI all the time".

- **BMO starts listening.** On the face page, when it is not muted, not speaking, not thinking,
  not driving and not in a game, the microphone waits for speech. Once you talk (120 ms of
  clear sound) it records, keeping the 0.4 s before your first word, and sends what you said
  1.2 s after you stop. Then it answers and listens again (0.7 s after it stops speaking, so it
  does not hear itself). No button is needed.
- **Talk button = mute / unmute** on the face page. Muting also stops BMO talking and drops the
  question in progress; the face shows `muted` and "Muted: press Talk to listen again". From any
  other page (menus, a game) Talk goes back to the face, listening. Settings item 5 is now
  "Microphone: listening / muted". Serial: `MUTE`, `UNMUTE`, `TALK` (= the button).
  BMO always starts unmuted (not saved).
- **Short sounds are not sent**: a click, a cough or a door needs more than ~0.2 s of
  speech-level sound after it starts, or it is dropped (`HANDS-FREE: a short sound, not sent`).
  The gateway also ignores recordings without words. Every sentence heard is one request on the
  AI's free plan: mute BMO when it should not listen (TV, many people talking).
- While BMO waits for speech the screen still blinks and repairs itself, the controller still
  works and reconnects; while it records the screen pauses as before. The distance laser is off
  while the microphone runs (it is only needed for driving, where BMO does not listen).
- "Stop listening on silence" (`VAD ON/OFF`) is removed: hands-free always stops on silence.
- Checked on a PC: `tests/handsfree_test.cpp` runs `Audio.h` with a fake microphone (9 s of
  quiet room, a 100 ms click, then speech) and `logic_test.cpp` has 3 new checks; not yet on the
  robot.

## V19.9: no mute, Talk reacts at once (replaced by V20.0)

Asked on the robot: "make it all the time unmuted so I can talk to the AI all the time", because
holding Talk 1 s for mute felt laggy.

- **No mute any more.** BMO starts ready to listen; the `muted` state, the hold-1 s action and
  the `MUTE` / `UNMUTE` commands are removed. The microphone still records **only after Talk is
  pressed** (as before), and stops ~1.2 s after you stop talking.
- **Talk acts on the press** (30 ms debounce), not on the release: before, a short press had to
  wait for the release to tell it from a 1 s hold. Stop is unchanged (on the press).
- `face-muted.png` now shows the "muted" face in the face gallery (the face itself is still one
  of the 31). The other 12 screen pictures are byte-identical.

## V19.8: the photo arrives whole (camera Wi-Fi)

The robot's log after V19.7: the camera now takes **whole** photos (`Photo taken: 20181 bytes,
whole JPEG`) and BMO reaches it (`CAMERA snapshot HTTP 200`), but sending the photo stopped after
3–4 KB, to the browser and to BMO alike (`Photo sent only 3072 of 20181 bytes`). The browser then
shows the top of the picture and grey below; BMO said "Photo taken (saved on the camera)".

- `BMO_Camera.ino` turns off Wi-Fi power saving (`WiFi.setSleep(false)`, as in Espressif's own
  camera example): with it on, the radio sleeps between router beacons and a transfer can stall.
- The send now gives up only after 5 s **without progress** (20 s in all), not after 5 s in all,
  and prints `Photo sent: N bytes in X ms (signal -NN dBm)`. The status line shows the Wi-Fi
  signal and says when it is weak (below -75 dBm: move the camera nearer the router; check the
  ESP32-CAM antenna jumper is set to the board antenna if no external antenna is fitted).
  The status is printed every 10 s while something is wrong and every 60 s once it works.
- BMO tries the download twice (the photo stays on the camera), prints
  `CAMERA photo try N: HTTP 200, X of Y bytes`, and says on screen why there is no photo:
  `Photo taken, but only 4 of 19 KB arrived: the camera's Wi-Fi is too weak`.

## V19.7: smaller code, and the camera photo shown whole on BMO

**Photo cut in half** (photo from the robot: the top of the picture, the rest grey in the browser
and navy on BMO). The JPEG the camera handed over was cut off: the missing part shows as grey
(browser) or as the navy frame BMO paints before the photo. The ESP32-CAM ran at a 20 MHz clock
with two frame buffers filled all the time in PSRAM, which it cannot always finish while Wi-Fi is
busy (a known ESP32-CAM problem). `BMO_Camera.ino` now:

- runs the camera at 10 MHz with one frame buffer that is filled only when a photo is asked for;
- uses a little more JPEG compression (quality 14 instead of 12);
- prints its state every 10 s (not set / camera failed / Wi-Fi connecting / "Camera IP: ..." with the
  exact `BMO_CAMERA_URL` line), so it is seen whenever the Serial Monitor is opened; BMO says
  `Camera not reachable: <address>` with the address it tried;
- keeps a frame only if it is a whole JPEG (starts FFD8, ends FFD9), with up to 4 tries; the
  Serial Monitor prints `Photo taken: N bytes, whole JPEG` or `Frame 1 incomplete ...`.
  Checked on a PC: a whole JPEG passes, one cut at 43 % is refused, padding after the end is fine.

**Photo wiped from BMO's screen.** The loop repainted the page on every pass, which cleared the
photo right after it was drawn. It now stays 10 s (any button or Talk ends it early).

**Smaller code (as asked).** 3,701 → 2,894 lines, 143 → 120 KB of source; the firmware 1,535,659 B.
Removed: the test-only commands `KEEP`, `SPI` (the screen stays at the proven 1 MHz), `HEAL`
(the repair is always on), `PADTEST` and the raw controller bytes, `STATS` and the game records,
the WAV voice path (the gateway always sends `audio/L16`), unused variables, the V18-only lines of
`LocalConfig.example.h` (an older `LocalConfig.h` that still has them compiles unchanged), and the
history comments (they are in this document). Repeated code was merged (one helper starts every
network job; the menus share one move routine). Behaviour is unchanged: 73 logic checks, XO and
4 in a Row, and the game drawing test pass, and all 13 screen pictures drawn by the code are
byte-identical to V19.6.

## V19.6: three games, one controller, Talk does Mute, Arabic voice test on the speaker

As asked on the robot:

- **Games: XO, 4 in a Row and Ping Pong** (all against BMO). Chess, Snake, Memory and Tank
  Battle are removed (`Chess.h` deleted, `Games.h` 17 KB -> 9.6 KB). The 2-player modes needed
  the second controller and are gone too. XO, 4 in a Row and Ping Pong play exactly as before
  (their pictures, drawn by the real code, are byte-identical). The game numbers inside stay the
  same, so the records saved in flash keep their meaning.
- **One controller.** The second controller never connected and its code is removed:
  `PAIR` (or `PAIR1`), `PADSTATUS`, `PADTEST`; Settings has one "Pair the controller" line. The
  paired controller is kept (same saved key).
- **GPIO4 (the broken Mute button) is not used at all**: not configured, not read. Hold
  **Talk 1 s** = microphone on/off; a short Talk press = talk; Stop = stop.
- **`SPEECHTEST AR`** (and `SPEECHTEST EN`, and Settings -> "Test Arabic voice") now also plays
  the gateway's test sentence on BMO's speaker ("مرحبا! أنا بيمو. هل تسمعني؟", 2.9 s): one command
  checks the gateway, the download and the speaker. The audio comes as base64 inside the reply;
  the new decoder (`bmo::base64Decode`, 4 unit tests) gives byte-identical audio to Python's on
  the real gateway reply.
- Size: the sketch is 143 KB of source (was 152 KB); the firmware 1,543,527 B (was 1,549,967 B).
  Most of the firmware is libraries (Wi-Fi, TLS, Bluetooth, screen), so removing games changes
  its size little.

## V19.5: games, driving, and why pairing fails

**Games** (Connect Four and Ping Pong are kept exactly as they were, as asked):

| Game | Before | Now |
|---|---|---|
| XO, Memory | moving the cursor recoloured two whole squares: ~0.25 s per move | the cursor is a yellow frame around the square: ~6x fewer pixels. Face-up Memory cards are light blue so the letter is readable |
| Tank Battle | each moving tank erased its whole 39x39 box: ~100 ms per 100 ms tick | only the strip the tank left behind and its old barrel |
| Snake | drew its 240 empty squares over the already dark screen at the start (~1.9 s) | skipped |
| Chess, XO, Snake, Memory, Tank | nothing repaired the screen during a game | the game is drawn off-screen every 0.5 s and 5 rows of it are sent (one row per window, ~60 ms); the whole screen is repaired every 32 s |

`tests/game_draw_test.cpp` plays every game for 12 x 1,500 frames with random input and
compares the fast drawing with a full redraw, pixel by pixel, after every frame: all pass. It found
three bugs that were fixed before release (a paddle covering a still ball, an erased tank box
cutting the other tank's barrel, two touching tanks redrawn in the wrong order).

`AUTORESET` now defaults to 60 s: at 15 s the full screen restart (~4.5 s with a white flash) ran a
third of the time, which looks like freezing. `AUTORESET 15` still sets 15 s.

**Driving.** The wheels did not turn. Two causes in the code:

- Driving used only controller reports newer than 0.3 s. An Xbox controller reports only changes,
  so with LB and the stick held still the wheels stopped after 0.3 s. Driving now uses the last
  report while the controller is connected. Losing the controller is caught by the Bluetooth link
  timeout (0.6 s), and driving stops after 2 s without any report ("move the stick a little").
  LB deadman, centred stick, Stop button, obstacle stop and the motor task's 150 ms lease are unchanged.
- The top power was 49 % (125/255, inherited from V18), which small gear motors may not start on.
  `SPEED <20-100>` (saved) sets it; the default 50 % gives the same power as before.
- `WHEELS`: the motor driver alone, without the controller or the laser (wheels lifted): left wheel
  forward 1 s, then right wheel 1 s, at the `SPEED` setting. Stop ends it.

**Pairing** now says why it failed, on the screen and in the Serial Monitor: every Xbox found
(name, address, signal), and the step that failed (none in pairing mode, more than one, could not
connect, refused the secure link, no gamepad service, no input reports).

## V19.4: controller connected but no input (`reports=0`)

On the robot: `P1 reconnected`, `connected=1`, but `reports=0`. Two causes are fixed, both checked
against a working ESP32 Xbox library (asukiaaa's XboxSeriesXControllerESP32 and its report parser):

- The report had to be **exactly** 16 bytes. The reference parser accepts 16 bytes **or more**
  (byte 15 bit 0 = Share). A controller that sends a longer report connected, and then every
  report was dropped. Now 16-64 bytes are accepted; Share is button bit 15 (`PADTEST` shows it).
  Unit-tested with a 17-byte report (69 checks pass).
- After connecting, BMO now reads every readable value of the controller's HID service before
  subscribing ("reading value is required for subscribe" in the reference library), and
  subscribes to every input report that can notify, not just one.
- `PADSTATUS` now also prints `raw=` (every report that arrived, understood or not) and the last
  report's bytes. `raw` going up while `reports` stays 0 means a layout BMO does not know: send
  that line.

## V19.3: why there is no voice, voice on every page, automatic screen restart

- **Answer shown but not spoken.** The live gateway returns speech for Arabic and English
  (checked: 7.8 s and 8.0 s of 24 kHz audio). So a silent answer is a robot-side problem, and
  until now its reason only went to the Serial Monitor. Now the screen says why, 6 s after the
  answer, e.g. `No voice: the speaker could not start` or `No voice: the gateway sent no voice
  (<code>)` (the gateway's `warnings` code). The Serial Monitor prints `NO VOICE: ...`.
- The answer used to be spoken only if you were still on the face page. Now BMO goes back to
  the face and speaks on any page, except during a game.
- **`AUTORESET <seconds>`** (saved, default 15, `AUTORESET 0` = off): a full screen restart
  (hardware RESET and the power-on start-up, then the page again) as a safety net for a screen
  that broke completely. It takes ~4.5 s at 1 MHz with a short white flash. It never runs
  during a game, a photo, driving, a question to the AI, or within 5 s of a press. The face's
  message (an answer, for example) is kept.

## V19.2: Talk does Mute too, and the screen repair goes row by row

- **Mute button broken → hold Talk 1 s.** A short Talk press (let go before 1 s) is Talk, as
  before. Holding Talk 1 s switches the microphone on or off. The Mute button (GPIO4) still
  works if it is fixed. Stop is unchanged. No pin change.
- **Coloured stripes and an upside-down "muted BMO" at the bottom** (photo from the robot).
  The band repair sent each 20-row band as one 28 KB block. One byte garbled on the wires turned
  the whole band blue, olive or yellow, or (a garbled orientation byte) drew it upside down at
  the opposite edge. The repair, and every full-screen fill (page change, game start), now go
  **one row per drawing window**, each started with a chip-select pulse. A garbled byte now
  spoils at most one row, and the repair redraws that row within 24 s. A second chip-select
  pulse also separates the orientation bytes from the window.
- `KEEP <ms>`: a screen test that changes how often all settings are re-sent (`KEEP 0` = never;
  not saved, a restart goes back to 500 ms).

The cause of the garbled bytes is still the wiring and power (see V19.1). These changes make
each fault smaller and shorter.

## V19.1: screen turned sideways or white, and a controller test

What you saw on V19: two pictures on the screen at once, one landscape and one portrait, stuck
together. Also, the screen went white now and then and came back by itself.

**Cause (from the code and the earlier screen tests, not measured):** a byte garbled on the
screen wires can do two things.

- It can reset the screen chip, or switch its display off. That shows as **white**.
- It can change the chip's orientation setting. Every drawing after that came out turned
  sideways: the **portrait copy**.

V19 re-sent all the settings every 2 s, so the screen came back. But whatever was drawn in
between stayed sideways until the band repair painted over it (up to 24 s).
`docs/TFT_TEST.md` showed the same kind of damage in every earlier screen test. The root cause
is electrical: long wires, and the LM2596 supply. The firmware can only limit the damage.

What V19.1 changes (no wiring or pin change):

| Change | Effect |
|---|---|
| Orientation and colour mode (`MADCTL`, `COLMOD`) are sent again in front of **every** drawing (`Display.h`, `setWindow`) | No drawing can come out sideways any more. Costs 4 bytes per drawing (~32 µs at 1 MHz) |
| All the screen settings are re-sent every **0.5 s** instead of every 2 s (`REASSERT_MS`) | A white screen lasts at most ~0.5 s |
| The reason for the last restart is printed at start-up and by `STATUS`. A power dip, crash or watchdog restart is also shown on the screen 10 s after start-up, e.g. `Restarted: power dip (brownout) (2x)` | Tells a screen glitch (no restart) apart from the whole board restarting (power problem) |
| New `PADTEST` command | Controller test: see step 8 |

**If it still goes white often:** the remaining fixes are in the wiring. Each needs your OK
first, because they change the hardware:

- a 33–100 Ω resistor in series with SCK, close to the ESP32;
- shorter SCK/MOSI/DC/CS wires, kept apart from the motor wires;
- a 100 µF capacitor across the screen's VCC and GND;
- a short, direct GND wire from the screen to the ESP32.

## What was wrong in V18.1 (and is fixed in V19)

Severity: 🔴 breaks a main feature, 🟠 serious, 🟡 minor.

| # | Problem in V18.1 | Evidence | V19 |
|---|---|---|---|
| 1 🔴 | **Every spoken question failed with HTTP 415.** It sent `Content-Type: application/octet-stream` (or `audio/wav`); the gateway accepts only `audio/L16;rate=16000;channels=1`. | `gateway/robot_gateway/app.py` `_parse_l16`; the live gateway answered 415 | Sends exactly `audio/L16;rate=16000;channels=1`. Verified live: HTTP 200. |
| 2 🔴 | **`LANG AR`/`LANG EN` did nothing**: the header was `X-Robot-Language`; the gateway reads `X-Robot-Lang`. | `app.py` `turn_audio` headers | `X-Robot-Lang` header, plus `"lang"` in typed questions. |
| 3 🟠 | **Buttons missed presses.** Buttons were read only by the main loop, which blocks for 0.7–3.7 s while drawing at 1 MHz (a full-screen fill = 460 KB = 3.7 s). The face was redrawn (~1.5 s) every 6.5 s for a "blink" that was never visible. | arithmetic from the code | A 5 ms button task queues presses; the face erases only its own shapes (blink = eyes only, ~0.1 s); menus share the mint background, so changing page no longer fills the screen. |
| 4 🟠 | **Home page froze for 4.5 s every 15 s** while it scanned for saved controllers. | `loop()` → `pairPad(i, true)` (blocking scan) | All Bluetooth pairing/reconnecting runs in its own task. |
| 5 🟠 | **Controllers: double presses and frozen games.** Pad state was treated as "gone" 300 ms after the last report. Xbox controllers may report only on change, so a held button produced a second press, and Ping Pong/Tank paddles stopped while a stick was held. | `getPad()` in `Controller.h` | Menus and games use the last report while connected. Driving still requires a report ≤ 300 ms old (unchanged safety). |
| 6 🟠 | **Robotic, harsh voice**: the 24 kHz answer was resampled to 16 kHz by dropping samples (no filter). | `decodeAudio()` | The speaker now plays at the answer's own rate (24 kHz). No resampling. |
| 7 🟠 | Chess redrew its header every second (0.55 s of blocking per second). | `pollPads()` timer | Header redrawn only when it changes; text is replaced, not the whole bar. |
| 8 🟠 | The camera's photo could be an old frame (1 frame buffer, "grab when empty"); the camera picture was upside down (no flip). | `BMO_Camera.ino` | 2 buffers + "grab latest" + 1 frame discarded; `set_vflip` + `set_hmirror` (`ROTATE_180`). |
| 9 🟡 | Conversation memory rules: an empty/invalid `ctx` was kept instead of cleared; `ignore: true` replies showed an error. | docs/PROTOCOL.md | Rules implemented and unit-tested. |
| 10 🟡 | Talk always recorded exactly 5 s. | `MIC_SAMPLES` | Stops ~1.2 s after you stop talking (switchable: `VAD OFF`), or when Talk is pressed again; 8 s maximum. If it never hears clear speech it records the full 8 s and sends it (never throws your question away). |
| 11 🟡 | Network task stack 12 KB for two TLS connections + JSON. | `startNet()` | 16 KB, pinned to core 0. |
| 12 🟡 | No way to tell *why* Arabic speech is silent. | — | `SPEECHTEST AR` asks the gateway which voice works and prints the provider error + fix hint; clear messages for 401/415/429/5xx; voice quota message. |
| 13 🟡 | The screen driver lacked the long-run measures proven in Flat 1.5. | `docs/TFT_TEST.md` | Chip-select pulse + window sent twice, all settings re-sent every 2 s (0.5 s in V19.1, plus the orientation before every drawing), and a band repair: one 20-row band repainted every 1.5 s (drawn off-screen first, so it does not flicker). |
| 14 🟡 | Dead code: V17 motor test, an unused anti-aliased face renderer, and an 82 KB embedded speech clip. | — | Removed. `TONE` plays a 1 s 440 Hz test tone instead of the speech clip. |

### New in V19

- **Arabic answers on the screen**: the gateway already sends Arabic shaped for display
  (`display.long_text`); V19 draws it right-to-left with the U8g2 Arabic font (needs the
  **U8g2** library; set `BMO_ARABIC_TEXT 0` at the top of `BMO.ino` to build without it).
- **Arabic voice choice**: Settings → "Arabic voice" or `VOICE FAHAD|SULTAN|LULWA|DEFAULT`
  (sent as `X-Robot-Voice`; English answers keep the gateway's English voice, Troy).
- **Photos on BMO's screen**: after `PHOTO` (or saying "take a picture" / "صورني") the photo
  is shown for 10 s (needs the V19 camera sketch: new `GET /photo` with the camera key).
- **Driving and the distance sensor** (your decision, 2026-12-15): nothing in front within the
  sensor's range → BMO keeps driving normally; something closer than **20 cm** → the wheels stop
  at once (forward is refused; pulling the stick back still reverses, since the sensor sees only
  the front); a broken or silent sensor → stop and disarm. Unit-tested (`classifyRange`).
- **Talk again = send now**; Talk while BMO speaks = interrupt it and listen.
- **Screen speed test**: `SPI 2`, `SPI 4`... (saved). If the picture breaks: `SPI 1`, or hold
  **Stop** while powering on (resets to 1 MHz). *(Removed in V19.7: the screen stays at 1 MHz.)*
- `SCREEN` restarts the screen; `HEAL OFF` turns the band repair off. *(`HEAL` removed in V19.7:
  the repair is always on.)*

### Unchanged on purpose

Pins and wiring (no GPIO changes), NVS (only BMO's own namespaces `bmo18settings`,
`bmo18stats`, `bmo18pads` are written; V18 language/volume carry over), TLS verification
(never disabled), the device token (local only), the camera on LAN only, motor duty limit
(~49 %), the 150 ms motor lease, Stop read directly by the motor task, game logic (tested).

## Decisions for you

1. ~~Distance sensor in open space~~: decided. "Nothing in range" (status 4) now counts as
   clear; "too close" (status 3) and near weak readings count as blocked; I2C/hardware errors
   still disarm.
2. **Screen speed.** The screen runs at a fixed 1 MHz (the `SPI` test command was removed in
   V19.7). A faster speed needs a firmware change and a long test with the 1000 µF capacitor
   installed. Even 4 MHz would make every screen change 4× faster.
3. **Gateway Arabic maths (not firmware).** "ما حاصل جمع سبعة وخمسة؟" gets a maths *drill*
   instead of "12": the word "جمع" switches the tutor to maths practice, and "وخمسة" (with the
   attached "و") is not parsed. "كم سبعة زائد خمسة؟" works. This needs a gateway fix + deploy.

## How to install (Arduino IDE)

1. Library Manager: install **LovyanGFX** (1.3.1), **NimBLE-Arduino** (2.x), **ArduinoJson**
   (7.x), **Adafruit VL53L0X**, and **U8g2** (by oliver, for the Arabic font).
2. Put the folder `BMO` somewhere new (not over V18). **Copy your filled `LocalConfig.h` from
   V18 into it** (it works unchanged). The blank one in the ZIP must be replaced.
3. Open `BMO/BMO.ino`. Tools: Board **ESP32S3 Dev Module**, USB CDC On Boot **Disabled**,
   Flash Size **16MB**, Partition **16M Flash (3MB APP/9.9MB FATFS)**, PSRAM **OPI PSRAM**,
   Flash Mode **QIO 80MHz**, Upload Speed **115200**, **Erase All Flash Before Sketch Upload:
   Disabled**, Port **COM7**.
4. Verify, then Upload. Serial Monitor: **115200**, line ending **Newline**.

## Hardware test (in this order; stop at the first failure and send the Serial log)

Put the robot on a box so the **wheels cannot touch anything** for all steps. For extra safety
unplug the motor wires from the DRV8833 OUT pins until step 9.

1. **Boot**: the screen turns mint, the face appears, the title reads `neutral`. Serial shows
   `BMO 21.0 starting (last restart: ...)`, `BMO 21.0 ready: listening` and `screen=1 buttons=1 mic=1 speaker=1 range=1 pwm=1 motorSafety=1 bluetooth=1`,
   then `WIFI CONNECTED | IP ...`. Send `STATUS`: `config: wifi=set token=set`.
   *If it says LocalConfig.h looks empty, copy your filled one into the folder.*
2. **Buttons**: press Talk → "Muted: press Talk to listen again" and the `muted` face; press
   Talk again → "I'm listening: just talk to me". Stop → "Stopped". Each press reacts once,
   even right after a face change. The eyes blink every 4–7 s.
3. **Speaker**: `TONE` → a clear 1 s beep. `VOLUME 40` / `VOLUME 80` change the loudness.
4. **Microphone**: `MIC` → talk for 4 s → you hear yourself. `MIC peak=` lines should rise
   while you speak (note the `floor` value).
5. **Gateway**: `HEALTH` → `Gateway OK, version 0.7.2`. `SPEECHTEST AR` →
   `Arabic voice OK: canopylabs/orpheus-arabic-saudi voice=...`.
6. **Typed questions**: `ASK what is seven plus five?` → Serial `AI turn HTTP 200`,
   `BMO (en, ...): ...12...`, `AI audio HTTP 200, audio/L16;rate=24000;channels=1`,
   `BMO SPEAKING: ... at 24000 Hz`, and you hear it. Then `ASK كم سبعة زائد خمسة؟` → Arabic text
   on the screen, Arabic speech.
7. **Voice (hands-free)**: on the face page, not muted, just ask a question and stop talking.
   Serial: `HEARD YOU: recording...`, about 1 s after you stop `RECORDED x s (you stopped
   talking)`, then `YOU SAID: ...`, the answer on screen and spoken, then
   `HANDS-FREE: waiting for you to talk` again. A clap should give `a short sound, not sent`. Try Arabic too. `LANG AR` / `LANG EN` / `LANG AUTO` force the language;
   `VOICE FAHAD` / `SULTAN` / `LULWA` choose the Arabic voice.
8. **Controller**: Settings → "Pair the controller" (or `PAIR`) while holding the Xbox pair
   button until the logo flashes fast. `PADSTATUS` while you move the sticks: `reports=` must
   increase. Then navigate: A opens, B goes back, D-pad moves.
9. **Games**: Games menu (two columns): XO, 4 in a Row, Ping Pong, Chess, Reversi, Snake,
   Breakout, Memory, Puzzle 15, Math Quiz (`GAME 1` … `GAME 10`). Y = level. Pong: A serves; the
   paddle must follow a stick that is *held still*. Chess: A picks a piece (dots show its moves), A
   again moves it. The View button no longer freezes XO. Say "play chess" to start it by voice.
10. **Camera**: upload `BMO_Camera.ino` to the ESP32-CAM (board AI Thinker ESP32-CAM; set Wi-Fi
    and a 12+ character password at the top). Its Serial Monitor prints `Camera IP: ...`; put
    `http://<that IP>` and the same password in `LocalConfig.h`, upload BMO again. `PHOTO` →
    the photo appears on BMO for 10 s, upright. Browser: `http://<IP>/latest` (user `bmo`).
    Say "take a picture" or "صورني" → photo + answer; the photo is saved on BMO. Camera page:
    Left/Right browse the saved photos, X deletes one; or say "show my photos".
11. **Driving (wheels lifted!)**: reconnect the motor wires. `DIST` → a valid distance. `DRIVE`,
    then X on the controller (or `ARM`). Release LB, centre the stick, hold LB, push slowly:
    both wheels forward? If one turns backwards: `FLIPA` or `FLIPB` (tell me which). Release LB
    → stops at once. In open space it keeps driving (`DIST` says "nothing in front"). Drive
    slowly towards a wall or hold a hand 15 cm in front → the wheels stop at once by themselves;
    pulling the stick back still reverses. Stop button → disarmed. Controller off → disarmed.
12. **Long run**: leave it on the face page 30 minutes. Note any stray lines or wrong colours
    (the row repair should remove them within 24 s, and AUTORESET restarts the screen every
    60 s). There should be no sideways copy, and a white screen should come back within about
    half a second. If the board restarts instead,
    the screen says `Restarted: ...` 10 s later: send `STATUS` and tell me the reason.

Send back: the Serial log of each failed step, which `FLIP` was needed, and the `MIC ... floor=`
values when quiet and when talking.

## Serial commands

`STATUS HELP WIFI HEALTH RESTART` · `MUTE UNMUTE TALK ASK <text>` · `LANG AUTO|EN|AR` ·
`VOICE FAHAD|SULTAN|LULWA|DEFAULT` · `VOLUME <0-100>` · `SPEECHTEST AR|EN` · `TONE MIC PLAY` ·
`STOP` · `HOME FACE FACES GAMES SETTINGS CAMERA` ·
`GAME 1..10 [EASY|HARD]` (XO, 4 in a Row, Ping Pong, Chess, Reversi, Snake, Breakout, Memory, Puzzle 15, Math Quiz) · `UP DOWN LEFT RIGHT A B X Y PAUSE` ·
`PAIR PADSTATUS` · `DRIVE ARM DISARM DIST FLIPA FLIPB WHEELS SPEED <20-100>` · `PHOTO` · `SCREEN AUTORESET <s>` · `SCREENSPEED 1|2|4 [SAVE]`

## Files

| File | Contents |
|---|---|
| `BMO.ino` | settings, certificates, `setup()`/`loop()` |
| `BmoLogic.h` | pure logic, unit-tested on a PC (`tests/logic_test.cpp`) |
| `Settings.h` | saved settings |
| `Display.h` | ILI9488 driver with the proven timing and repair measures, text helpers |
| `TextSlot.h` | text that redraws only its changed letters (also used by the game test) |
| `Range.h` | VL53L0X |
| `Audio.h` | speaker (any rate), microphone, end of speech |
| `Buttons.h` | button task |
| `BMO_Network.h` | Wi-Fi, gateway, camera, diagnostics (background task) |
| `HttpBody.h` | reading reply bodies and one-connection turn replies without busy-waiting (`tests/body_test.cpp`) |
| `Controller.h` | Xbox controllers (Bluetooth task), motors and driving rules |
| `Games.h`, `GamesBoard.h`, `GamesArcade.h`, `BoardLogic.h` | the 10 games |
| `Gallery.h` | photos saved on BMO's flash |
| `Face.h` | face and the message area (English/Arabic) |
| `Interface.h` | pages, input, Serial commands, network results |
