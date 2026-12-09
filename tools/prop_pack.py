"""Props pack -> 785 scenery props (M5): binary glTF with embedded PNG -> .glb + cooked texture per prop.

    python tools/prop_pack.py <PSX-Waste/glb> --out assets/mods/scenery/props [--texcook build/.../texcook]

For every x.glb writes props/x/x.glb whose image points to x.png (the game loads x.dds next to it, see
te/assets/model_data.hpp) and cooks the embedded PNG to x.dds (BC1/BC3, max 128 px, PSX). The PNG
itself is not kept. Only the standard library (plus texcook from this repo).
"""

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile


def read_glb(path):
    d = open(path, "rb").read()
    magic, version, _ = struct.unpack_from("<III", d, 0)
    if magic != 0x46546C67 or version != 2:
        raise SystemExit(f"{path}: not a glTF 2.0 binary")
    o, gltf, binary = 12, None, b""
    while o < len(d):
        n, kind = struct.unpack_from("<II", d, o)
        chunk = d[o + 8:o + 8 + n]
        if kind == 0x4E4F534A:
            gltf = json.loads(chunk)
        elif kind == 0x004E4942:
            binary = chunk
        o += 8 + n
    return gltf, binary


def write_glb(path, gltf, binary):
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * (-len(js) % 4)
    binary += b"\0" * (-len(binary) % 4)
    body = struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(binary), 0x004E4942) + binary
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("glb_dir")
    ap.add_argument("--out", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args(argv)
    for name in sorted(os.listdir(a.glb_dir)):
        if not name.endswith(".glb"):
            continue
        stem = name[:-4]
        gltf, binary = read_glb(os.path.join(a.glb_dir, name))
        images = gltf.get("images", [])
        if len(images) != 1 or "bufferView" not in images[0]:
            raise SystemExit(f"{name}: expected one embedded image")
        bv = gltf["bufferViews"][images[0]["bufferView"]]
        png = binary[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
        gltf["images"] = [{"uri": stem + ".png"}]
        folder = os.path.join(a.out, stem)
        os.makedirs(folder, exist_ok=True)
        write_glb(os.path.join(folder, stem + ".glb"), gltf, binary)
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, stem + ".png")
            with open(src, "wb") as f:
                f.write(png)
            subprocess.run([a.texcook, src, os.path.join(folder, stem + ".dds"), "--max-size", "128"], check=True)
        print(f"{stem}: {len(png)} B texture", file=sys.stderr)


if __name__ == "__main__":
    main()
