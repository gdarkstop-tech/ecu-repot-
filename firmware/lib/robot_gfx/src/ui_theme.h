// BMO's colour look for the 3.5" screen (480 x 320): palette and shared pieces (background,
// cards, header, controller-button hints). Every screen uses these, so the games, menus and
// diagnostics look like one product.
#pragma once
#include "gfx_assets.h"
#include "gfx_canvas.h"

namespace ui {

using gfx::Canvas;
using gfx::Color;
using gfx::rgb;

constexpr int kW = 480, kH = 320;

namespace pal {
constexpr Color bgTop = rgb(0x113540), bgBottom = rgb(0x071419);
constexpr Color card = rgb(0x15404A), cardTop = rgb(0x1B4C57), cardBottom = rgb(0x123740);
constexpr Color edge = rgb(0x2C6A75), shadow = rgb(0x02090C);
constexpr Color text = rgb(0xF2FBF8), dim = rgb(0xA4CBC5), faint = rgb(0x5F8F8A);
constexpr Color mint = rgb(0x7AE7C7), teal = rgb(0x2EC4B6), bmo = rgb(0x63C7B2);
constexpr Color coral = rgb(0xFF6B6B), coralDeep = rgb(0xE84A5F);
constexpr Color sky = rgb(0x4DD4F9), skyDeep = rgb(0x2B9EE0);
constexpr Color gold = rgb(0xFFD166), purple = rgb(0xB39DFF), danger = rgb(0xFF5D5D);
// Xbox controller face buttons
constexpr Color padA = rgb(0x5DC21E), padB = rgb(0xE0453A), padX = rgb(0x2F8FE5), padY = rgb(0xF2C230);
}  // namespace pal

void background(Canvas& c);
// Rounded card with a soft shadow and a 1 px light edge on top.
void card(Canvas& c, float x, float y, float w, float h, float r = 16, Color top = pal::cardTop,
          Color bottom = pal::cardBottom);
// Title (and optional subtitle) at the top-left; returns the baseline used.
void header(Canvas& c, const char* title, const char* subtitle = nullptr);
// A rounded "pill" label: returns its width.
float pill(Canvas& c, float x, float y, const char* label, Color fill, Color fg, const gfx::Font& f = gfx::kFontSmall);
// Controller button hint: a coloured round button with its letter, then the label. Returns the end x.
float hint(Canvas& c, float x, float baseline, char button, const char* label);
Color buttonColor(char button);  // 'A', 'B', 'X', 'Y' (others: grey)

}  // namespace ui
