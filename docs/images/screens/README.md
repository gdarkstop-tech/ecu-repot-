# BMO screen pictures

These PNGs show the robot's screen: nine faces and eight game screens. They are not photos and not mock-ups. The firmware's own drawing code (`Face.h`, `Games.h`, `BmoLogic.h` in `firmware/arduino/BMO`) is compiled on a PC. Each drawing call is then written out as an SVG shape instead of being sent to the TFT.

| File | What it is |
|---|---|
| `shim.h` | PC stand-in for the parts of Arduino and LovyanGFX that the drawing code uses (480 × 320, same colours) |
| `shots.cpp` | Sets up each face and game, calls the real draw functions, saves one SVG each |
| `inc/Preferences.h` | Empty stand-in. The PC build never saves settings |
| `render.js` | Turns the SVGs into 960 × 640 PNGs with Playwright |

## Make them again

Run from the repository root, on Linux or macOS with g++ and Node + Playwright:

```bash
mkdir -p /tmp/bmo-shots/out /tmp/bmo-shots/png
```

```bash
g++ -std=c++17 -I docs/images/screens/inc -I docs/images/screens -I firmware/arduino docs/images/screens/shots.cpp -o /tmp/bmo-shots/shots
```

```bash
(cd /tmp/bmo-shots && ./shots)
```

```bash
node docs/images/screens/render.js /tmp/bmo-shots/out /tmp/bmo-shots/png
```

After a change to the face or game drawing code, run these again and copy the new PNGs here.

Known limit: Arabic text is switched off in this PC build (`BMO_ARABIC_TEXT 0`), so the pictures only show English messages.
