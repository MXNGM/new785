"""Hedge piece for fences (kind 4): Source/assets/pack/fences/fence/hedge/hedge.glb + hedge.dds.

    python Tools/make_hedge.py --out Source/assets/pack/fences/fence --texcook build/windows/bin/RelWithDebInfo/texcook.exe

A 2 m long bevelled box (0.9 m wide, 1.3 m high) along +X from 0 to 2 with a procedural green leaf texture; the game repeats it
along each barrier=hedge way (fences.txt line "4 hedge 0 2"). Standard library only (plus texcook).
"""

import argparse
import json
import math
import os
import random
import struct
import subprocess
import tempfile
import zlib


def png(path, size, pixels):
    raw = b"".join(b"\0" + bytes(sum(([r, g, b] for r, g, b in pixels[y * size:(y + 1) * size]), [])) for y in range(size))
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def leaf_texture(path, size=64):
    rnd = random.Random(785)
    pixels = []
    for y in range(size):
        for x in range(size):
            n = rnd.randint(-22, 22)
            speck = rnd.random() < 0.12
            pixels.append((max(0, 40 + n // 2 - (18 if speck else 0)), max(0, min(255, 92 + n - (30 if speck else 0))), max(0, 36 + n // 2)))
    png(path, size, pixels)


def build_glb(path):
    profile = [(-0.45, 0.0), (-0.45, 0.9), (-0.28, 1.3), (0.28, 1.3), (0.45, 0.9), (0.45, 0.0)]
    length = 2.0
    pos, nrm, uv, idx = [], [], [], []
    total = sum(math.dist(profile[i], profile[i + 1]) for i in range(len(profile) - 1))
    run = 0.0
    for i in range(len(profile) - 1):
        (z0, y0), (z1, y1) = profile[i], profile[i + 1]
        seg = math.dist((z0, y0), (z1, y1))
        nz, ny = (y1 - y0) / seg, -(z1 - z0) / seg
        base = len(pos)
        for x, z, y, u in ((0.0, z0, y0, 0.0), (length, z0, y0, 2.0), (length, z1, y1, 2.0), (0.0, z1, y1, 0.0)):
            pos.append((x, y, z))
            nrm.append((0.0, ny, nz))
        v0, v1 = run / total * 3.0, (run + seg) / total * 3.0
        uv.extend([(0.0, v0), (2.0, v0), (2.0, v1), (0.0, v1)])
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
        run += seg
    blob = b"".join(struct.pack("<fff", *p) for p in pos) + b"".join(struct.pack("<fff", *n) for n in nrm)
    blob += b"".join(struct.pack("<ff", *t) for t in uv) + b"".join(struct.pack("<H", i) for i in idx)
    blob += b"\0" * (-len(blob) % 4)
    n = len(pos)
    views = [{"buffer": 0, "byteOffset": 0, "byteLength": n * 12}, {"buffer": 0, "byteOffset": n * 12, "byteLength": n * 12},
             {"buffer": 0, "byteOffset": n * 24, "byteLength": n * 8}, {"buffer": 0, "byteOffset": n * 32, "byteLength": len(idx) * 2}]
    acc = [{"bufferView": 0, "componentType": 5126, "count": n, "type": "VEC3", "min": [0.0, 0.0, -0.45], "max": [length, 1.3, 0.45]},
           {"bufferView": 1, "componentType": 5126, "count": n, "type": "VEC3"},
           {"bufferView": 2, "componentType": 5126, "count": n, "type": "VEC2"},
           {"bufferView": 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"}]
    gltf = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "hedge"}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
            "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0}, "doubleSided": True}],
            "textures": [{"source": 0}], "images": [{"uri": "hedge.png"}], "bufferViews": views, "accessors": acc,
            "buffers": [{"byteLength": len(blob)}]}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + blob)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args()
    folder = os.path.join(a.out, "hedge")
    os.makedirs(folder, exist_ok=True)
    build_glb(os.path.join(folder, "hedge.glb"))
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "hedge.png")
        leaf_texture(src)
        subprocess.run([a.texcook, src, os.path.join(folder, "hedge.dds"), "--max-size", "64"], check=True)


if __name__ == "__main__":
    main()
