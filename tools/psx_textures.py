"""PSX scenery textures from the owner's asset packs (dev tool, needs Pillow).

    python tools/psx_textures.py --buildings <buildings dir> --metro <Metro_PSX dir> --urban <URBAN dir> --out <png dir>
    then texcook every PNG: texcook <png> assets/mods/scenery/<group>/<name>.dds --format bc1

Outputs (small, 15-bit colour like the PS1):
  buildings/facades.png  32x512, 8 styles stacked; style k: rows 64k..64k+31 upper floor, +32..+63 ground floor
  buildings/roofs.png    64x64 flat roof (darkened concrete)
  platforms/top.png      64x64 tiles (2 m), platforms/edge.png 32x32 tactile strip, platforms/side.png 32x32 concrete
  track/ballast.png      32x32 gravel, track/sleeper.png 64x16 concrete sleeper, track/rail.png 16x16 steel
  track/bed.png          64x64 top of the ballast bed with 4 sleepers painted in (seen from afar)
  roads.png              128x256: bands of 64 rows: two-lane (top half of --road), four-lane, plain asphalt, path paving
  noise.png              128x128 grey macro noise for the ground (--noise, Screaming Brain Studios, CC0)
"""
import argparse
import os

from PIL import Image, ImageChops

# (upper, ground) cells of the 32 px grid of buildings/diffuse_.jpg (256x256 atlas).
FACADE_STYLES = [
    ((1, 0), (0, 5)),  # grey tenement
    ((2, 3), (2, 5)),  # cream block
    ((4, 3), (4, 6)),  # cream, white door
    ((6, 3), (6, 4)),  # pink brick, shop
    ((5, 5), (5, 6)),  # glass office
    ((3, 3), (3, 5)),  # cream block 2
    ((0, 3), (0, 5)),  # tenement, arched windows
    ((6, 0), (5, 1)),  # industrial, grey
]


def posterize15(img):
    img = img.convert("RGB")
    return img.point(lambda v: (v >> 3) << 3 | (v >> 5))


def seamless(img):
    w, h = img.size
    shifted = ImageChops.offset(img, w // 2, h // 2)
    mask = Image.new("L", (w, h))
    px = mask.load()
    for y in range(h):
        for x in range(w):
            dx = abs(x - (w - 1) / 2) / (w / 2)
            dy = abs(y - (h - 1) / 2) / (h / 2)
            px[x, y] = int(255 * max(0.0, 1.0 - max(dx, dy)) ** 0.5)
    return Image.composite(img, shifted, mask)


def fit(img, size, box=None):
    if box:
        img = img.crop(box)
    return img.convert("RGB").resize(size, Image.LANCZOS)


def save(img, out, rel):
    path = os.path.join(out, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    posterize15(img).save(path)
    print(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--buildings", required=True)
    ap.add_argument("--metro", required=True)
    ap.add_argument("--urban", required=True)
    ap.add_argument("--road", required=True, help="four-lane road texture (lanes run left to right)")
    ap.add_argument("--noise", required=True, help="tileable grey noise, e.g. SBS Perlin_02-128x128.png")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    metro = os.path.join(a.metro, "Textures")
    urban = os.path.join(a.urban, "textures")

    atlas = Image.open(os.path.join(a.buildings, "diffuse_.jpg")).convert("RGB")
    facades = Image.new("RGB", (32, 64 * len(FACADE_STYLES)))
    for k, (upper, ground) in enumerate(FACADE_STYLES):
        for band, (cx, cy) in enumerate((upper, ground)):
            cell = atlas.crop((cx * 32, cy * 32, cx * 32 + 32, cy * 32 + 32))
            facades.paste(cell, (0, 64 * k + 32 * band))
    save(facades, a.out, "buildings/facades.png")
    roof = fit(Image.open(os.path.join(metro, "ConcreteBare.png")), (64, 64))
    save(roof.point(lambda v: int(v * 0.7)), a.out, "buildings/roofs.png")

    save(fit(Image.open(os.path.join(metro, "Tiles.png")), (64, 64)), a.out, "platforms/top.png")
    save(fit(Image.open(os.path.join(metro, "TactilePaving.png")), (32, 32)), a.out, "platforms/edge.png")
    save(fit(Image.open(os.path.join(urban, "concrete_bare.jpg")), (32, 32), (0, 0, 92, 60)), a.out, "platforms/side.png")

    rails = Image.open(os.path.join(metro, "road_rails.jpg")).convert("RGB")
    save(seamless(fit(rails, (32, 32), (40, 0, 80, 40))), a.out, "track/ballast.png")
    save(fit(rails.crop((157, 52, 166, 222)).transpose(Image.ROTATE_90), (64, 16)), a.out, "track/sleeper.png")
    save(fit(Image.open(os.path.join(metro, "metal_01.jpg")), (16, 16)), a.out, "track/rail.png")

    # Bed top: u across (3.1 m, sleeper 2.6 m centred), v along 4 sleeper spacings, one sleeper per quarter.
    gravel = seamless(fit(rails, (32, 32), (40, 0, 80, 40)))
    bed = Image.new("RGB", (64, 64))
    for ty in range(2):
        for tx in range(2):
            bed.paste(gravel, (tx * 32, ty * 32))
    sleeper = fit(rails.crop((157, 52, 166, 222)).transpose(Image.ROTATE_90), (54, 5))
    for k in range(4):
        bed.paste(sleeper, (5, k * 16 + 6))
    save(bed, a.out, "track/bed.png")

    road = Image.open(a.road).convert("RGB")
    w, h = road.size
    roads = Image.new("RGB", (128, 256))
    roads.paste(fit(road, (128, 64), (0, 0, w, h // 2)), (0, 0))
    roads.paste(fit(road, (128, 64)), (0, 64))
    roads.paste(fit(road, (128, 64), (0, h * 135 // 250, w, h * 175 // 250)), (0, 128))
    roads.paste(fit(Image.open(os.path.join(urban, "sidewalk.jpg")), (128, 64)), (0, 192))
    save(roads, a.out, "roads.png")
    noise = Image.open(a.noise).convert("L").resize((128, 128), Image.LANCZOS)
    path = os.path.join(a.out, "noise.png")
    noise.save(path)
    print(path)


if __name__ == "__main__":
    main()
