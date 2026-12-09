"""Simple PSX lineside models (M5): boxes with a small palette texture -> 785 props (.glb + .dds).

    python tools/psx_models.py --out assets/mods/scenery/props [--texcook build/.../texcook]

Writes <out>/<name>/<name>.glb (image <name>.png, the game loads <name>.dds next to it) and cooks the
palette to <name>.dds. Models stand on y = 0; the catenary mast's arm points to +X (towards the track),
signals and the shelter face -Z. Only the standard library (plus texcook from this repo).
"""

import argparse
import json
import os
import struct
import subprocess
import tempfile
import zlib

PALETTE = {
    "concrete": (150, 148, 140), "steel": (92, 96, 100), "dark": (38, 40, 42), "red": (200, 40, 30),
    "green": (40, 180, 70), "yellow": (230, 190, 40), "white": (225, 225, 215), "lamp": (255, 240, 190),
    "wood": (120, 84, 52), "roof": (70, 72, 76), "glass": (120, 150, 165), "rust": (110, 70, 50),
    "orange": (210, 120, 40), "blue": (40, 70, 150), "grey": (120, 120, 120), "black": (15, 15, 15),
    "leaf": (46, 86, 38), "leaf2": (62, 104, 44), "grass": (104, 128, 52), "grass2": (132, 138, 62),
}
NAMES = list(PALETTE)
CELL = 4  # texels per colour (keeps colours apart in the mip chain)


def box(c, s, color):
    return (c, s, color)


# name -> boxes (centre x y z, size x y z, colour). Units: metres.
MODELS = {
    # Catenary mast: pole at the origin, arm towards +X (the track), contact wire height ~6 m.
    "catenary_mast": [
        box((0, 3.75, 0), (0.28, 7.5, 0.28), "steel"),
        box((0, 0.15, 0), (0.6, 0.3, 0.6), "concrete"),
        box((1.7, 6.9, 0), (3.6, 0.1, 0.1), "steel"),
        box((1.7, 6.2, 0), (3.6, 0.08, 0.08), "steel"),
        box((3.4, 6.55, 0), (0.08, 0.8, 0.08), "steel"),
        box((0.25, 6.55, 0), (0.25, 0.35, 0.25), "white"),
    ],
    # Main signal: faces -Z (trains come from -Z), lights top to bottom.
    "signal": [
        box((0, 2.3, 0), (0.16, 4.6, 0.16), "steel"),
        box((0, 4.6, -0.05), (0.42, 1.3, 0.22), "black"),
        box((0, 5.05, -0.17), (0.2, 0.2, 0.04), "green"),
        box((0, 4.7, -0.17), (0.2, 0.2, 0.04), "red"),
        box((0, 4.35, -0.17), (0.2, 0.2, 0.04), "yellow"),
        box((0, 3.6, -0.06), (0.5, 0.35, 0.03), "white"),
        box((0, 0.1, 0), (0.5, 0.2, 0.5), "concrete"),
    ],
    # Shunting signal (Tm): short, two lights.
    "signal_shunt": [
        box((0, 1.1, 0), (0.14, 2.2, 0.14), "steel"),
        box((0, 2.3, -0.04), (0.34, 0.55, 0.18), "black"),
        box((0, 2.42, -0.14), (0.16, 0.16, 0.04), "blue"),
        box((0, 2.18, -0.14), (0.16, 0.16, 0.04), "white"),
        box((0, 0.1, 0), (0.4, 0.2, 0.4), "concrete"),
    ],
    "platform_lamp": [
        box((0, 2.25, 0), (0.12, 4.5, 0.12), "steel"),
        box((0.35, 4.45, 0), (0.8, 0.08, 0.08), "steel"),
        box((0.7, 4.32, 0), (0.4, 0.15, 0.25), "dark"),
        box((0.7, 4.23, 0), (0.32, 0.04, 0.18), "lamp"),
    ],
    "bench": [
        box((-0.8, 0.22, 0), (0.08, 0.44, 0.4), "steel"),
        box((0.8, 0.22, 0), (0.08, 0.44, 0.4), "steel"),
        box((0, 0.46, 0), (1.9, 0.05, 0.42), "wood"),
        box((0, 0.75, 0.19), (1.9, 0.35, 0.05), "wood"),
    ],
    # Bush: a lumpy cluster of green blocks, about 1.2 m high.
    "bush": [
        box((0, 0.35, 0), (1.3, 0.7, 1.1), "leaf"),
        box((0.3, 0.7, 0.1), (0.8, 0.6, 0.7), "leaf2"),
        box((-0.35, 0.6, -0.2), (0.7, 0.6, 0.6), "leaf"),
        box((0.05, 0.95, -0.05), (0.45, 0.4, 0.4), "leaf2"),
    ],
    # Grass tuft: thin blades crossed in a star, about 0.5 m high.
    "grass_tuft": [
        box((0.0, 0.275, 0.0), (0.05, 0.55, 0.05), "grass"),
        box((0.12, 0.200, 0.05), (0.05, 0.4, 0.05), "grass2"),
        box((-0.1, 0.310, 0.08), (0.05, 0.62, 0.05), "leaf2"),
        box((0.05, 0.225, -0.12), (0.05, 0.45, 0.05), "grass"),
        box((-0.14, 0.170, -0.07), (0.05, 0.34, 0.05), "grass2"),
        box((0.17, 0.150, -0.1), (0.05, 0.3, 0.05), "grass"),
        box((-0.04, 0.250, 0.16), (0.05, 0.5, 0.05), "grass2"),
        box((0.09, 0.180, 0.14), (0.05, 0.36, 0.05), "leaf2"),
    ],
    # Shelter (wiata): open towards -Z.
    "shelter": [
        box((-1.9, 1.25, 0.6), (0.1, 2.5, 0.1), "steel"),
        box((1.9, 1.25, 0.6), (0.1, 2.5, 0.1), "steel"),
        box((-1.9, 1.25, -0.6), (0.1, 2.5, 0.1), "steel"),
        box((1.9, 1.25, -0.6), (0.1, 2.5, 0.1), "steel"),
        box((0, 2.55, 0), (4.2, 0.1, 1.8), "roof"),
        box((0, 1.4, 0.65), (3.8, 2.0, 0.04), "glass"),
        box((-1.92, 1.4, 0.05), (0.04, 2.0, 1.1), "glass"),
        box((0, 0.46, 0.35), (2.0, 0.05, 0.4), "wood"),
        box((-0.9, 0.22, 0.35), (0.06, 0.44, 0.35), "steel"),
        box((0.9, 0.22, 0.35), (0.06, 0.44, 0.35), "steel"),
    ],
}


def png(width, height, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def palette_png():
    w, h = CELL * len(NAMES), CELL
    row = []
    for name in NAMES:
        row += list(PALETTE[name]) * CELL
    return png(w, h, [row] * h)


def uv(color):
    i = NAMES.index(color)
    return ((i + 0.5) / len(NAMES), 0.5)


FACES = [  # normal, 4 corners (unit cube, counter-clockwise seen from outside)
    ((1, 0, 0), [(1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1)]),
    ((-1, 0, 0), [(-1, -1, 1), (-1, 1, 1), (-1, 1, -1), (-1, -1, -1)]),
    ((0, 1, 0), [(-1, 1, -1), (-1, 1, 1), (1, 1, 1), (1, 1, -1)]),
    ((0, -1, 0), [(-1, -1, 1), (-1, -1, -1), (1, -1, -1), (1, -1, 1)]),
    ((0, 0, 1), [(1, -1, 1), (1, 1, 1), (-1, 1, 1), (-1, -1, 1)]),
    ((0, 0, -1), [(-1, -1, -1), (-1, 1, -1), (1, 1, -1), (1, -1, -1)]),
]


def mesh(boxes):
    pos, nrm, tex, idx = [], [], [], []
    for (cx, cy, cz), (sx, sy, sz), color in boxes:
        u = uv(color)
        for n, corners in FACES:
            base = len(pos)
            for x, y, z in corners:
                pos.append((cx + x * sx / 2, cy + y * sy / 2, cz + z * sz / 2))
                nrm.append(n)
                tex.append(u)
            idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return pos, nrm, tex, idx


def glb(name, boxes):
    pos, nrm, tex, idx = mesh(boxes)
    bpos = b"".join(struct.pack("<3f", *p) for p in pos)
    bnrm = b"".join(struct.pack("<3f", *n) for n in nrm)
    btex = b"".join(struct.pack("<2f", *t) for t in tex)
    bidx = b"".join(struct.pack("<H", i) for i in idx)
    bidx += b"\0" * (-len(bidx) % 4)
    views, offset = [], 0
    for data, target in ((bpos, 34962), (bnrm, 34962), (btex, 34962), (bidx, 34963)):
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": target})
        offset += len(data)
    binary = bpos + bnrm + btex + bidx
    mn = [min(p[k] for p in pos) for k in range(3)]
    mx = [max(p[k] for p in pos) for k in range(3)]
    gltf = {
        "asset": {"version": "2.0", "generator": "785 tools/psx_models.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "materials": [{"name": "palette", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0}}],
        "textures": [{"source": 0, "sampler": 0}], "samplers": [{"magFilter": 9728, "minFilter": 9984}],
        "images": [{"uri": name + ".png"}],
        "buffers": [{"byteLength": len(binary)}],
        "bufferViews": views,
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": mn, "max": mx},
            {"bufferView": 1, "componentType": 5126, "count": len(pos), "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": len(pos), "type": "VEC2"},
            {"bufferView": 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
        ],
    }
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    body = struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(binary), 0x004E4942) + binary
    return struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args(argv)
    pal = palette_png()
    for name, boxes in MODELS.items():
        folder = os.path.join(a.out, name)
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, name + ".glb"), "wb") as f:
            f.write(glb(name, boxes))
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, name + ".png")
            with open(src, "wb") as f:
                f.write(pal)
            subprocess.run([a.texcook, src, os.path.join(folder, name + ".dds"), "--format", "bc1"], check=True,
                           stdout=subprocess.DEVNULL)
        print(name)


if __name__ == "__main__":
    main()
