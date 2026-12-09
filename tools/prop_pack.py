"""Props and fences pack -> 785 scenery models (M5): binary glTF with embedded images -> .glb + cooked textures.

    python tools/prop_pack.py <PSX-Waste/glb> --out assets/mods/scenery/props [--texcook build/.../texcook]
    python tools/prop_pack.py <Fences/metal_fence/x.glb> ... --out assets/mods/scenery/fences

For every x.glb writes <out>/x/x.glb whose images point to <name>.png (the game loads <name>.dds next to
it, see te/assets/model_data.hpp) and cooks each embedded PNG/JPEG to <name>.dds (BC1/BC3, max 128 px,
PSX). One image is named x, more keep their glTF image names. The source images are not kept. Only the standard library (plus texcook from this repo).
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


def safe_name(name):
    stem = os.path.splitext(name)[0] if name.lower().endswith((".png", ".jpg", ".jpeg")) else name
    return "".join(c if c.isalnum() or c in "-_" else "_" for c in stem)


def pack(path, out, texcook):
    stem = os.path.basename(path)[:-4]
    gltf, binary = read_glb(path)
    folder = os.path.join(out, stem)
    os.makedirs(folder, exist_ok=True)
    images = []
    for i, img in enumerate(gltf.get("images", [])):
        if "bufferView" not in img:
            raise SystemExit(f"{path}: image {i} is not embedded")
        bv = gltf["bufferViews"][img["bufferView"]]
        data = binary[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
        name = stem if len(gltf["images"]) == 1 else safe_name(img.get("name") or f"{stem}_{i}")
        images.append({"uri": name + ".png"})
        ext = ".jpg" if img.get("mimeType") == "image/jpeg" else ".png"
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, name + ext)
            with open(src, "wb") as f:
                f.write(data)
            subprocess.run([texcook, src, os.path.join(folder, name + ".dds"), "--max-size", "128"], check=True)
        print(f"{stem}: {name} {len(data)} B", file=sys.stderr)
    gltf["images"] = images
    write_glb(os.path.join(folder, stem + ".glb"), gltf, binary)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="+", help="folders of .glb files or single .glb files")
    ap.add_argument("--out", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args(argv)
    for src in a.inputs:
        files = [src] if src.endswith(".glb") else [os.path.join(src, n) for n in sorted(os.listdir(src)) if n.endswith(".glb")]
        for path in files:
            pack(path, a.out, a.texcook)


if __name__ == "__main__":
    main()
