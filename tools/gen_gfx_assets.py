"""Generate the anti-aliased fonts and sprites for the colour (ILI9488 480x320) screens.

    python tools/gen_gfx_assets.py      # rewrites firmware/lib/robot_gfx/src/gfx_assets.{h,cpp}

Fonts : Inter (SIL Open Font License 1.1, system font) for text and numbers, and Fredoka
        (OFL 1.1, tools/fonts/, from the @fontsource/fredoka package) for playful titles and
        buttons; 4-bit coverage per pixel, ASCII 32..126.
Pieces: DejaVu Sans chess glyphs (Bitstream Vera / DejaVu licence: free use, embedding allowed).
        Two 8-bit masks per piece, so pieces can be painted in any colours:
          body  = the solid silhouette of the piece,
          lines = its outline and inner detail lines.
Rendered 4x larger and averaged down, so every edge is smooth. The output is deterministic, so
regenerating without changes gives an identical file.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "firmware" / "lib" / "robot_gfx" / "src"
INTER = "/usr/share/fonts/opentype/inter/Inter-{}.otf"
FREDOKA = str(Path(__file__).resolve().parent / "fonts" / "fredoka-latin-{}-normal.woff")
DEJAVU = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"

# name, font file pattern, weight, pixel size
FONTS = [
    ("kFontSmall", INTER, "SemiBold", 15),
    ("kFontBody", INTER, "SemiBold", 19),
    ("kFontTitle", INTER, "Bold", 28),
    ("kFontHuge", INTER, "ExtraBold", 52),
    ("kFontPlay", FREDOKA, "600", 17),      # buttons, labels
    ("kFontPlayMid", FREDOKA, "700", 24),   # card titles, banners
    ("kFontPlayBig", FREDOKA, "700", 34),   # game titles
]
FIRST, LAST = 32, 126
SS = 4  # supersampling factor for sprites

# piece order matches gfx::Piece (King, Queen, Rook, Bishop, Knight, Pawn); white glyphs are outlines
PIECE_WHITE = "♔♕♖♗♘♙"
PIECE_SIZES = [("kPieces32", 32), ("kPieces22", 22)]


def font_block(name: str, path: str, weight: str, size: int) -> tuple[str, str]:
    font = ImageFont.truetype(path.format(weight), size)
    family = "Inter" if path == INTER else "Fredoka"
    ascent, descent = font.getmetrics()
    glyphs, data = [], bytearray()
    for cp in range(FIRST, LAST + 1):
        ch = chr(cp)
        adv = round(font.getlength(ch))
        ox, oy, x1, y1 = font.getbbox(ch, anchor="ls")  # relative to the pen on the baseline
        w, h = x1 - ox, y1 - oy
        if ch == " " or w <= 0 or h <= 0:
            glyphs.append((cp, 0, 0, 0, 0, adv, len(data)))
            continue
        mask = Image.new("L", (w, h), 0)
        ImageDraw.Draw(mask).text((-ox, -oy), ch, font=font, fill=255, anchor="ls")
        px = mask.tobytes()
        off = len(data)
        for i in range(0, w * h, 2):  # 4 bits per pixel, high nibble first
            a = (px[i] + 8) // 17
            b = (px[i + 1] + 8) // 17 if i + 1 < w * h else 0
            data.append((min(a, 15) << 4) | min(b, 15))
        glyphs.append((cp, w, h, ox, oy, adv, off))
    rows = ",\n".join(f"    {{{cp}, {w}, {h}, {ox}, {oy}, {adv}, {off}}}" for cp, w, h, ox, oy, adv, off in glyphs)
    body = (f"// {family} {weight} {size}px\n"
            f"static const uint8_t {name}Bits[] = {{{_hex(data)}}};\n"
            f"static const Glyph {name}Glyphs[] = {{\n{rows}}};\n"
            f"const Font {name} = {{{name}Glyphs, {len(glyphs)}, {name}Bits, {ascent}, {descent}, "
            f"{ascent + descent + max(2, size // 6)}}};\n")
    return f"extern const Font {name};  // {family} {weight} {size}px\n", body


def _hex(data: bytes | bytearray) -> str:
    parts = [f"0x{b:02x}" for b in data]
    return "\n" + ",\n".join(", ".join(parts[i:i + 24]) for i in range(0, len(parts), 24)) + "\n"


def piece_masks(size: int) -> list[tuple[bytes, bytes]]:
    big = size * SS
    font = ImageFont.truetype(DEJAVU, int(big * 0.86))
    out = []
    for ch in PIECE_WHITE:
        lines = Image.new("L", (big, big), 0)
        d = ImageDraw.Draw(lines)
        d.text((big / 2, big * 0.93), ch, font=font, fill=255, anchor="ms")  # middle, baseline
        # Silhouette: everything not reachable from the border (the outside) belongs to the piece.
        solid = lines.point(lambda v: 255 if v > 96 else 0)
        ImageDraw.floodfill(solid, (0, 0), 128)
        body = solid.point(lambda v: 0 if v == 128 else 255)
        out.append((body.resize((size, size), Image.Resampling.BOX).tobytes(),
                    lines.resize((size, size), Image.Resampling.BOX).tobytes()))
    return out


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    decls, defs = [], []
    for name, path, weight, size in FONTS:
        d, b = font_block(name, path, weight, size)
        decls.append(d)
        defs.append(b)
    for name, size in PIECE_SIZES:
        masks = piece_masks(size)
        body = bytearray(b"".join(m[0] for m in masks))
        lines = bytearray(b"".join(m[1] for m in masks))
        decls.append(f"extern const PieceSet {name};  // {size}x{size} chess pieces (DejaVu Sans glyphs)\n")
        defs.append(f"static const uint8_t {name}Body[] = {{{_hex(body)}}};\n"
                    f"static const uint8_t {name}Lines[] = {{{_hex(lines)}}};\n"
                    f"const PieceSet {name} = {{{size}, {name}Body, {name}Lines}};\n")
    banner = "// GENERATED by tools/gen_gfx_assets.py - do not edit by hand.\n"
    (OUT / "gfx_assets.h").write_text(
        banner + "// Inter and Fredoka fonts: SIL Open Font License 1.1. Chess pieces: DejaVu Sans glyphs.\n"
        "#pragma once\n#include \"gfx_font.h\"\n\nnamespace gfx {\n\n" + "".join(decls) + "\n}  // namespace gfx\n")
    (OUT / "gfx_assets.cpp").write_text(banner + "#include \"gfx_assets.h\"\n\nnamespace gfx {\n\n"
                                        + "\n".join(defs) + "\n}  // namespace gfx\n")
    print(f"wrote {OUT / 'gfx_assets.h'} and gfx_assets.cpp "
          f"({(OUT / 'gfx_assets.cpp').stat().st_size // 1024} KB source)")


if __name__ == "__main__":
    main()
