"""Procedural PSX ballast (gravel) textures at 128x128, seamless, 15-bit colour (no asset pack needed).

    python tools/make_ballast.py --out assets/mods/scenery/track --texcook <texcook.exe>

track/ballast.dds: gravel for the ballast slopes. track/bed.dds: top of the bed, u across 3.1 m (sleeper 2.6 m centred),
v along 4 sleeper spacings, one concrete sleeper per quarter (same layout as tools/psx_textures.py, twice the size).
"""
import argparse
import os
import random
import subprocess
import tempfile

from PIL import Image, ImageDraw

SIZE = 128


def posterize(img):
    return img.point(lambda v: (v >> 3) * 255 // 31)


def gravel(seed=7):
    rnd = random.Random(seed)
    img = Image.new("RGB", (SIZE, SIZE), (118, 112, 102))
    d = ImageDraw.Draw(img)
    for _ in range(1500):
        x, y = rnd.randrange(SIZE), rnd.randrange(SIZE)
        r = rnd.choice((1, 1, 2, 2, 3))
        v = rnd.randint(70, 175)
        tint = rnd.choice(((0, 0, 0), (6, 2, -4), (-4, -2, 4)))
        col = (min(255, max(0, v + tint[0])), min(255, max(0, v - 4 + tint[1])), min(255, max(0, v - 12 + tint[2])))
        for ox in (-SIZE, 0, SIZE):
            for oy in (-SIZE, 0, SIZE):
                d.ellipse((x + ox - r, y + oy - r, x + ox + r, y + oy + r), fill=col)
    return img


def sleeper(w, h, seed=3):
    rnd = random.Random(seed)
    img = Image.new("RGB", (w, h), (128, 126, 120))
    px = img.load()
    for x in range(w):
        for y in range(h):
            n = rnd.randint(-10, 10)
            edge = 14 if y in (0, h - 1) else 0
            c = 128 + n - edge
            px[x, y] = (c, c - 2, c - 8)
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args()
    g = gravel()
    bed = g.copy()
    for k in range(4):
        bed.paste(sleeper(108, 10), (10, k * 32 + 12))
    for name, img in (("ballast", g), ("bed", bed)):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, name + ".png")
            posterize(img).save(src)
            subprocess.run([a.texcook, src, os.path.join(a.out, name + ".dds"), "--format", "bc1"], check=True,
                           stdout=subprocess.DEVNULL)
        print(name)


if __name__ == "__main__":
    main()
