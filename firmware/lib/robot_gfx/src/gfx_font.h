// Anti-aliased bitmap fonts and sprite sets for the colour canvas (data in gfx_assets.cpp).
#pragma once
#include <stdint.h>

namespace gfx {

struct Glyph {
  uint16_t cp;     // Unicode code point
  uint8_t w, h;    // bitmap size (0 for a space)
  int8_t xoff;     // bitmap left edge relative to the pen position
  int8_t yoff;     // bitmap top edge relative to the baseline (negative = above)
  uint8_t adv;     // pen advance
  uint32_t off;    // offset into Font::bits (4-bit coverage, high nibble first, row-major)
};

struct Font {
  const Glyph* glyphs;  // sorted by code point
  uint16_t count;
  const uint8_t* bits;
  uint8_t ascent, descent, lineHeight;
};

const Glyph* findGlyph(const Font& f, uint32_t cp);

// Chess pieces: two 8-bit masks per piece (size x size each), in Piece order.
enum class Piece : uint8_t { King, Queen, Rook, Bishop, Knight, Pawn };
struct PieceSet {
  uint8_t size;
  const uint8_t* body;   // solid silhouette
  const uint8_t* lines;  // outline and inner details
};

}  // namespace gfx
