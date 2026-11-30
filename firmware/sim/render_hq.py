"""PPM renders of the colour screens -> PNG files and one contact sheet.

    python3 render_hq.py <dir with .ppm> <docs/media>

Writes docs/media/hq/<name>.png (480x320, exactly the frame buffer the firmware draws) and
docs/media/hq_screens.png (all screens, labelled). Renders, not photos of the physical panel.
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

LABEL_FONT = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"


def main() -> None:
    src, media = Path(sys.argv[1]), Path(sys.argv[2])
    out = media / "hq"
    out.mkdir(parents=True, exist_ok=True)
    shots = []
    anim = []
    for ppm in sorted(src.glob("*.ppm")):
        img = Image.open(ppm).convert("RGB")
        if ppm.stem.startswith("anim_"):
            anim.append(img)
            continue
        img.save(out / f"{ppm.stem}.png", optimize=True)
        shots.append((ppm.stem, img))
    if anim:  # a recorded session: the arcade running from scripted controller input
        frames = [f.quantize(colors=255, method=Image.Quantize.MEDIANCUT) for f in anim]
        frames[0].save(media / "hq_arcade_session.gif", save_all=True, append_images=frames[1:], duration=80,
                       loop=0, optimize=True)
        print(f"{len(anim)} frames -> {media / 'hq_arcade_session.gif'}")
    if not shots:
        sys.exit("no renders found")
    cols, pad, lab = 2, 24, 34
    w, h = shots[0][1].size
    rows = (len(shots) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + pad) + pad, rows * (h + pad + lab) + pad), (12, 18, 22))
    d = ImageDraw.Draw(sheet)
    try:
        f = ImageFont.truetype(LABEL_FONT, 18)
    except OSError:
        f = ImageFont.load_default()
    for i, (name, img) in enumerate(shots):
        x = pad + (i % cols) * (w + pad)
        y = pad + (i // cols) * (h + pad + lab)
        d.text((x, y), name.split("_", 1)[1].replace("_", " "), fill=(190, 225, 218), font=f)
        sheet.paste(img, (x, y + lab))
    sheet.save(media / "hq_screens.png", optimize=True)
    print(f"{len(shots)} screens -> {out} and {media / 'hq_screens.png'}")


if __name__ == "__main__":
    main()
