"""OLED arcade frames -> docs/media/oled_arcade.png (labelled sheet) + oled_arcade.gif (session)."""
from __future__ import annotations

import sys
from pathlib import Path

from render_media import frame_to_image, load_frames, write_sheet

src, out = Path(sys.argv[1]), Path(sys.argv[2])
names = sorted((p.stem for p in src.glob("a*.frames")), key=lambda n: int(n.split("_")[0][1:]))
tiles = [(n.split("_", 1)[1], frame_to_image(load_frames(src / f"{n}.frames")[0], 3)) for n in names]
write_sheet(tiles, out / "oled_arcade.png", order=[t[0] for t in tiles])
frames = [frame_to_image(f, 3) for f in load_frames(src / "session.frames")]
frames[0].save(out / "oled_arcade.gif", save_all=True, append_images=frames[1:], duration=40, loop=0, optimize=True)
print(f"{len(tiles)} OLED arcade screens + {len(frames)}-frame session -> {out}")
