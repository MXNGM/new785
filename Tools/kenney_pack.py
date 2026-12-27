"""Kenney kit (CC0) -> 785 props: glb with an external texture (Textures/<name>.png) + uniform scale.

    python Tools/kenney_pack.py "<kit>/Models/GLB format" --out Source/assets/pack/<pack>/prop --scale 2.0
        --names shipping-container-a detail-tank ... [--texcook build/windows/bin/RelWithDebInfo/texcook.exe]

Embeds the texture named in each glb (colormap.png, planks.png, ...), multiplies the node scales (Kenney kits are about half real size; baked into the vertices) and hands the result
to tools/prop_pack.py, which cooks the texture to DDS (PSX, max 128 px). Names are written with '_' instead of '-'.
Only the standard library plus this repository's tools.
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
    total = 12 + 8 + len(js) + 8 + len(binary)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(binary), 0x004E4942) + binary)


def prepare(src_dir, name, scale, tmp):
    gltf, binary = read_glb(os.path.join(src_dir, name + ".glb"))
    uri = gltf["images"][0]["uri"]
    png = open(os.path.join(src_dir, uri), "rb").read()
    offset = len(binary) + (-len(binary) % 4)
    binary = binary + b"\0" * (offset - len(binary)) + png
    gltf.setdefault("bufferViews", []).append({"buffer": 0, "byteOffset": offset, "byteLength": len(png)})
    gltf["buffers"][0]["byteLength"] = len(binary) + (-len(binary) % 4)
    gltf["images"] = [{"bufferView": len(gltf["bufferViews"]) - 1, "mimeType": "image/png", "name": name}]
    binary = bytearray(binary)
    done = set()
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            ai = prim["attributes"]["POSITION"]
            if ai in done:
                continue
            done.add(ai)
            acc = gltf["accessors"][ai]
            view = gltf["bufferViews"][acc["bufferView"]]
            base = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
            stride = view.get("byteStride", 12)
            for k in range(acc["count"]):
                o = base + k * stride
                x, y, z = struct.unpack_from("<fff", binary, o)
                struct.pack_into("<fff", binary, o, x * scale, y * scale, z * scale)
            acc["min"] = [c * scale for c in acc["min"]]
            acc["max"] = [c * scale for c in acc["max"]]
    # the loader ignores node scales: the mirror (-1) of Kenney's nodes is dropped, the uniform scale is baked into the vertices
    for node in gltf["nodes"]:
        node.pop("scale", None)
        if "translation" in node:
            node["translation"] = [c * scale for c in node["translation"]]
    binary = bytes(binary)
    out = os.path.join(tmp, name.replace("-", "_") + ".glb")
    write_glb(out, gltf, binary)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", required=True)
    ap.add_argument("--scale", type=float, default=2.0)
    ap.add_argument("--names", nargs="+", required=True)
    ap.add_argument("--texcook", default="texcook")
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    prop_pack = os.path.join(here, "..", "tools", "prop_pack.py")
    with tempfile.TemporaryDirectory() as tmp:
        files = [prepare(a.src, n, a.scale, tmp) for n in a.names]
        subprocess.run([sys.executable, "-I", prop_pack, *files, "--out", a.out, "--texcook", a.texcook], check=True)


if __name__ == "__main__":
    main()
