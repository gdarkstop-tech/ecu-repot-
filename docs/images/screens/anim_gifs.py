# Turns the PNG frames from anim.cpp + render.js into GIFs (one palette per GIF, no flicker).
# Run inside the frames folder (see anim.cpp). Needs Pillow.
import os
from PIL import Image

def make(d, out, size=(720, 480)):
    n = len([f for f in os.listdir("png_" + d) if f.endswith(".png")])
    times = [int(x) for x in open(d + "/times.txt").read().split()]
    frames = [Image.open("png_%s/f%03d.png" % (d, i)).convert("RGB").resize(size, Image.LANCZOS) for i in range(n)]
    sample = frames[:: max(1, n // 16)]
    mont = Image.new("RGB", (size[0], size[1] * len(sample)))
    for k, f in enumerate(sample):
        mont.paste(f, (0, k * size[1]))
    pal = mont.quantize(colors=64, method=Image.Quantize.MEDIANCUT)
    q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    os.makedirs("../anim", exist_ok=True)
    q[0].save("../anim/" + out, save_all=True, append_images=q[1:], duration=times[:n], loop=0, optimize=False, disposal=1)
    print(out, n, "frames", sum(times[:n]) / 1000, "s")

for d, out in [("face", "bmo-face-talk.gif"), ("faces", "bmo-faces.gif"), ("pong", "bmo-pong.gif"), ("xo", "bmo-xo.gif"), ("c4", "bmo-connect4.gif")]:
    make(d, out)
