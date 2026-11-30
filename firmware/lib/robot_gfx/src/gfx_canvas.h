// Colour canvas with anti-aliased drawing, for the 3.5" ILI9488 (480 x 320) screen.
//
// Pixels are 3 bytes (R, G, B), the format the ILI9488 takes over SPI (it uses the top 6 bits of
// each byte), so a finished buffer is sent to the panel as it is. Every shape is drawn from its
// exact geometry (signed distance at each pixel centre -> coverage), so edges are smooth at any
// size and position, with no visible pixel steps.
//
// A Canvas can cover the whole screen or only a band of it (window): drawing uses SCREEN
// coordinates and anything outside the window is skipped. The robot can therefore draw a frame in
// strips (e.g. 480 x 40 = 57 KB of internal RAM each) or only redraw a changed rectangle, and get
// exactly the pixels a full-screen draw would give (unit-tested).
//
// Portable C++ (no Arduino): the same code renders the previews on a PC.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "gfx_font.h"

namespace gfx {

struct Color {
  uint8_t r, g, b;
};
constexpr Color rgb(uint32_t hex) { return Color{(uint8_t)(hex >> 16), (uint8_t)(hex >> 8), (uint8_t)hex}; }
Color mix(Color a, Color b, float t);  // t = 0 -> a, 1 -> b
Color lighten(Color c, float t);       // towards white
Color darken(Color c, float t);        // towards black

struct Rect {
  int x, y, w, h;
  bool empty() const { return w <= 0 || h <= 0; }
};
Rect unite(Rect a, Rect b);

enum class Align : uint8_t { Left, Center, Right };

class Canvas {
 public:
  // buf holds win.w * win.h * 3 bytes; the window is part of a screenW x screenH screen.
  Canvas(uint8_t* buf, int screenW, int screenH);  // whole screen
  Canvas(uint8_t* buf, int screenW, int screenH, Rect window);

  int width() const { return sw_; }
  int height() const { return sh_; }
  Rect window() const { return win_; }
  const uint8_t* pixels() const { return buf_; }

  // Optional extra clip (screen coordinates), e.g. to keep a scrolling list inside its card.
  void setClip(Rect r);
  void clearClip();

  void clear(Color c);
  Color get(int x, int y) const;               // screen coordinates (must be inside the window)
  void blend(int x, int y, Color c, uint8_t alpha);  // clipped

  // ---- shapes (float coordinates; alpha 0..255 applies to the whole shape)
  void fillRect(float x, float y, float w, float h, Color c, uint8_t alpha = 255);
  void fillRoundRect(float x, float y, float w, float h, float r, Color c, uint8_t alpha = 255);
  void strokeRoundRect(float x, float y, float w, float h, float r, float t, Color c, uint8_t alpha = 255);
  void gradientRoundRect(float x, float y, float w, float h, float r, Color top, Color bottom, uint8_t alpha = 255);
  void fillCircle(float cx, float cy, float r, Color c, uint8_t alpha = 255);
  void strokeCircle(float cx, float cy, float r, float t, Color c, uint8_t alpha = 255);
  void gradientCircle(float cx, float cy, float r, Color top, Color bottom, uint8_t alpha = 255);
  void line(float x0, float y0, float x1, float y1, float width, Color c, uint8_t alpha = 255);  // round caps
  void fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, Color c, uint8_t alpha = 255);
  void arc(float cx, float cy, float r, float t, float a0, float a1, Color c, uint8_t alpha = 255);  // radians
  // Soft effects: a blurred rounded-rect shadow and a round glow (light) fading to nothing.
  void shadow(float x, float y, float w, float h, float r, float blur, Color c, uint8_t alpha);
  void glow(float cx, float cy, float r, Color c, uint8_t alpha);
  // Whole-window vertical gradient (backgrounds).
  void verticalGradient(Color top, Color bottom);

  // ---- masks, text and sprites
  void drawMask(const uint8_t* alpha8, int w, int h, int x, int y, Color c, uint8_t alpha = 255);
  // Text: (x, y) is the left/centre/right end of the BASELINE. UTF-8; unknown characters are skipped.
  int text(const Font& f, float x, float y, const char* utf8, Color c, Align a = Align::Left, uint8_t alpha = 255);
  static int textWidth(const Font& f, const char* utf8);
  // Chess piece centred in a size x size box at (x, y): body colour, line colour.
  void piece(const PieceSet& set, Piece p, int x, int y, Color body, Color lines, uint8_t alpha = 255);

 private:
  template <typename Coverage>
  void shade(float x0, float y0, float x1, float y1, Color c, uint8_t alpha, Coverage cov);
  void put(int x, int y, Color c, uint8_t alpha);  // no clipping (caller clipped)

  uint8_t* buf_;
  int sw_, sh_;
  Rect win_;
  Rect clip_;
};

}  // namespace gfx
