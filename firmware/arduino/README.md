# BMO Arduino IDE firmware

- `BMO/` — the robot (ESP32-S3). Open `BMO/BMO.ino`. Needs your filled `BMO/LocalConfig.h`
  (copy `LocalConfig.example.h`; the filled file is git-ignored and must never be shared).
- `BMO_Camera/` — the ESP32-CAM (separate board, LAN only).
- `tests/` — PC unit tests: `g++ -std=c++17 logic_test.cpp -o t && ./t` (also `chess_test.cpp`, `xo_test.cpp`).

Audit, changes, install steps and the hardware test procedure: `docs/BMO_V19.md`.
`V18_README.txt` is the original V18 package note, kept for history.
