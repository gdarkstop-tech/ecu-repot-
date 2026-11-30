// BMO's colour look for the 3.5" screen (480 x 320): palette and shared pieces (background, top
// tab bar, bottom hint bar, cards, buttons, icons and game art). Every screen uses these, so the
// games, menus and diagnostics look like one product: deep navy, neon accents, one bright colour
// per game, playful rounded titles (Fredoka), clear text (Inter).
#pragma once
#include "gfx_assets.h"
#include "gfx_canvas.h"

namespace ui {

using gfx::Canvas;
using gfx::Color;
using gfx::rgb;

constexpr int kW = 480, kH = 320;

namespace pal {
constexpr Color bgTop = rgb(0x11284D), bgBottom = rgb(0x060F24);
constexpr Color cardTop = rgb(0x18345F), cardBottom = rgb(0x0F2347), card = rgb(0x142C55);
constexpr Color well = rgb(0x0A1733), edge = rgb(0x2F5D9A), shadow = rgb(0x020814);
constexpr Color text = rgb(0xF4F8FF), dim = rgb(0xA8BEDF), faint = rgb(0x6C84AD), ink = rgb(0x0E1C3A);
constexpr Color cyan = rgb(0x3DDCF5), neon = rgb(0x2F8CFF);
constexpr Color mint = rgb(0x6EF0C8), teal = rgb(0x2EC4B6), bmo = rgb(0x5CC9B5), bmoScreen = rgb(0xA8F0D2);
constexpr Color coral = rgb(0xFF5A6E), coralDeep = rgb(0xE23B55), sky = rgb(0x4DD4F9), skyDeep = rgb(0x2B9EE0);
constexpr Color gold = rgb(0xFFC94A), yellow = rgb(0xFFD23F), red = rgb(0xFF3B47), green = rgb(0x3DDC6A);
constexpr Color purple = rgb(0x8E6CF0), orange = rgb(0xFF9A3D), danger = rgb(0xFF4D5E);
// Xbox controller face buttons
constexpr Color padA = rgb(0x5DC21E), padB = rgb(0xE0453A), padX = rgb(0x2F8FE5), padY = rgb(0xF2C230);
}  // namespace pal

void background(Canvas& c);
// Top tab bar: BMO + "BMO Games", then a tab with the current game underlined in its colour.
void topBar(Canvas& c, const char* game, Color accent);
// Title (and optional subtitle) at the top-left (screens without a tab bar).
void header(Canvas& c, const char* title, const char* subtitle = nullptr);
// Rounded card with a soft shadow and a light top edge.
void card(Canvas& c, float x, float y, float w, float h, float r = 16, Color top = pal::cardTop,
          Color bottom = pal::cardBottom);
// A rounded "pill" label: returns its width.
float pill(Canvas& c, float x, float y, const char* label, Color fill, Color fg, const gfx::Font& f = gfx::kFontSmall);
// Controller button hint: a coloured round button with its letter, then the label. Returns the end x.
// button: 'A' 'B' 'X' 'Y', 'D' = D-pad, 'M' = Menu button.
float hint(Canvas& c, float x, float baseline, char button, const char* label);
struct Hint {
  char button;
  const char* label;
};
void hintBar(Canvas& c, const Hint* hints, int n);  // the bar along the bottom of the screen
Color buttonColor(char button);
// A big button; `selected` = glowing outline. Icon drawn by the caller inside (x+10..x+40).
void button(Canvas& c, float x, float y, float w, float h, const char* label, Color color, bool filled, bool selected,
            const gfx::Font& f = gfx::kFontPlay);
// Fits text: the first font in which `s` is at most maxW wide.
const gfx::Font& fit(const char* s, float maxW, const gfx::Font& big, const gfx::Font& small);

// ---- icons (centred at cx, cy; s = size in pixels)
void bmoFace(Canvas& c, float x, float y, float w, float h, bool happy = false);  // BMO's screen face
void bmoMascot(Canvas& c, float x, float y, float scale);  // BMO waving, top-left at (x, y), ~100 x 150
void personIcon(Canvas& c, float cx, float cy, float s, Color col);
void trophy(Canvas& c, float cx, float cy, float s);
void crown(Canvas& c, float cx, float cy, float s, Color col = pal::gold);
void dpadIcon(Canvas& c, float cx, float cy, float s, Color col);
void menuIcon(Canvas& c, float cx, float cy, float s, Color col);
void pauseIcon(Canvas& c, float cx, float cy, float s, Color col);
void checkBadge(Canvas& c, float cx, float cy, float r);
void clockIcon(Canvas& c, float cx, float cy, float s, Color col);
void gamepadIcon(Canvas& c, float cx, float cy, float w, Color body, Color detail);
void disc(Canvas& c, float cx, float cy, float r, bool yellow, uint8_t alpha = 255);  // glossy game disc

// Game art for menu tiles and title screens, in a box of about 80 x 56 at scale 1.
enum GameIcon : uint8_t {
  kIconChess, kIconXo, kIconSnake, kIconFour, kIconPong, kIconBricks, kIconMemory, kIconBlocks,
  kIconSimon, kIconRps, kIconReaction, kIconCheckers, kIconTanks, kIconSnakeDuel
};
void gameArt(Canvas& c, int icon, float cx, float cy, float scale = 1.0f);
// XO marks
void markX(Canvas& c, float cx, float cy, float s, uint8_t alpha = 255, bool glow = true);
void markO(Canvas& c, float cx, float cy, float s, uint8_t alpha = 255, bool glow = true);

}  // namespace ui
