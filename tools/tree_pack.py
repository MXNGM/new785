"""Tree pack -> 785 scenery trees (M5): binary FBX models + PNG textures -> one atlas + one mesh file.

    python tools/tree_pack.py <tree_pack_1.1 folder> --out assets/mods/scenery/trees
    texcook assets/mods/scenery/trees/trees.png assets/mods/scenery/trees/trees.dds --format bc3

Writes trees.png (atlas of the 128 px textures, cooked to trees.dds) and trees.txt:
    texture trees.dds
    model <name> <kind>          kind = te::world::Tree::variant (0 deciduous, 1 conifer, 2 small)
    v x y z nx ny nz u v         metres, y up, uv with v down (atlas)
    f a b c                      vertex indices within the model, counter-clockwise seen from outside
The game picks a model of the tree's kind with a fixed seed, so every load looks the same.
Only the standard library: FBX binary 7.x and 8-bit RGBA PNG.
"""

import argparse
import math
import os
import struct
import sys
import zlib

TILE = 128
COLUMNS = 8
# Summer models only (autumn colours look wrong next to green grass); tree26 and tree27 have their crown
# mapped too high. Scale: the pack is in centimetres.
KINDS = {
    0: ["tree02", "tree03", "tree08", "tree11", "tree15", "tree16", "tree17", "tree18", "tree19", "tree20",
        "tree21", "tree22", "tree23", "tree24", "tree25"],
    1: ["tree01", "tree04", "tree05", "tree06", "tree07", "tree09", "tree10", "tree12", "tree14"],
    2: ["bush02", "bush04", "bush06", "bush08"],
}
SCALE = {0: 0.0085, 1: 0.0090, 2: 0.0040}  # ASSUMPTION: ~10.5 m trees, ~3 m bushes


# ---------------------------------------------------------------- FBX (binary)

def fbx_parse(path):
    d = open(path, "rb").read()
    if not d.startswith(b"Kaydara FBX Binary"):
        raise SystemExit(f"{path}: not a binary FBX")
    big = struct.unpack_from("<I", d, 23)[0] >= 7500
    scalars = {"Y": "<h", "C": "<?", "I": "<i", "F": "<f", "D": "<d", "L": "<q"}
    arrays = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "?"}

    def prop(o):
        t = chr(d[o])
        o += 1
        if t in scalars:
            return struct.unpack_from(scalars[t], d, o)[0], o + struct.calcsize(scalars[t])
        if t in arrays:
            n, enc, clen = struct.unpack_from("<III", d, o)
            raw = d[o + 12:o + 12 + clen]
            if enc:
                raw = zlib.decompress(raw)
            return list(struct.unpack(f"<{n}{arrays[t]}", raw)), o + 12 + clen
        if t in "SR":
            n = struct.unpack_from("<I", d, o)[0]
            return d[o + 4:o + 4 + n], o + 4 + n
        raise SystemExit(f"{path}: unknown FBX property type {t!r}")

    def node(o):
        if big:
            end, nprops, _ = struct.unpack_from("<QQQ", d, o)
            o += 24
        else:
            end, nprops, _ = struct.unpack_from("<III", d, o)
            o += 12
        if end == 0:
            return None, o
        name = d[o + 1:o + 1 + d[o]].decode("ascii")
        o += 1 + d[o]
        props = []
        for _ in range(nprops):
            v, o = prop(o)
            props.append(v)
        kids = []
        while o < end:
            k, o = node(o)
            if k is None:
                break
            kids.append(k)
        return (name, props, kids), end

    out, o = [], 27
    while o < len(d) - 13:
        n, o = node(o)
        if n is None:
            break
        out.append(n)
    return out


def fbx_find(nodes, name):
    for n in nodes:
        if n[0] == name:
            yield n
        yield from fbx_find(n[2], name)


def fbx_mesh(path):
    """Triangles as lists of (position, normal, uv) corners; the pack has one triangulated mesh per file."""
    geo = next(fbx_find(fbx_parse(path), "Geometry"))
    kids = {k[0]: k for k in geo[2]}
    pos = kids["Vertices"][1][0]
    idx = kids["PolygonVertexIndex"][1][0]
    uvl = {k[0]: k[1] for k in kids["LayerElementUV"][2]}
    nrl = {k[0]: k[1] for k in kids["LayerElementNormal"][2]}
    if uvl["MappingInformationType"][0] != b"ByPolygonVertex" or nrl["MappingInformationType"][0] != b"ByPolygonVertex":
        raise SystemExit(f"{path}: expected per-corner UVs and normals")
    uv, uvi, nrm = uvl["UV"][0], uvl["UVIndex"][0], nrl["Normals"][0]
    polys, cur = [], []
    for c, i in enumerate(idx):
        vi = ~i if i < 0 else i
        cur.append((tuple(pos[3 * vi:3 * vi + 3]), tuple(nrm[3 * c:3 * c + 3]), (uv[2 * uvi[c]], uv[2 * uvi[c] + 1])))
        if i < 0:
            polys.append(cur)
            cur = []
    tris = []
    for p in polys:
        tris += [[p[0], p[k], p[k + 1]] for k in range(1, len(p) - 1)]
    return tris


# ---------------------------------------------------------------- PNG (8-bit RGB/RGBA, not interlaced)

def png_read(path):
    d = open(path, "rb").read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: not a PNG")
    o, idat = 8, b""
    while o < len(d):
        n, kind = struct.unpack_from(">I4s", d, o)
        body = d[o + 8:o + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, inter = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ctype not in (2, 6) or inter:
                raise SystemExit(f"{path}: only 8-bit RGB/RGBA PNG")
        elif kind == b"IDAT":
            idat += body
        o += 12 + n
    bpp = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line if bpp == 4 else bytearray(b"".join(bytes(line[i:i + 3]) + b"\xff" for i in range(0, stride, 3))))
        prev = line
    return w, h, rows


def png_write(path, w, h, rows):
    raw = b"".join(b"\x00" + bytes(r) for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xffffffff)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# ---------------------------------------------------------------- pack

def fmt(x):
    s = f"{x:.4f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack", help="tree_pack_1.1 folder (models/*.fbx, textures/*.png)")
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)

    names = [(kind, n) for kind in sorted(KINDS) for n in KINDS[kind]]
    rows_n = math.ceil(len(names) / COLUMNS)
    aw, ah = COLUMNS * TILE, rows_n * TILE
    atlas = [bytearray(aw * 4) for _ in range(ah)]
    lines = ["# 785 scenery trees, generated by tools/tree_pack.py from tree_pack_1.1 (do not edit)",
             "texture trees.dds"]
    total = 0
    for slot, (kind, name) in enumerate(names):
        w, h, px = png_read(os.path.join(args.pack, "textures", name + ".png"))
        if (w, h) != (TILE, TILE):
            raise SystemExit(f"{name}.png: expected {TILE}x{TILE}")
        tx, ty = (slot % COLUMNS) * TILE, (slot // COLUMNS) * TILE
        for y in range(TILE):
            atlas[ty + y][tx * 4:(tx + TILE) * 4] = px[y]
        tris = fbx_mesh(os.path.join(args.pack, "models", name + ".fbx"))
        k = SCALE[kind]
        lines.append(f"model {name} {kind}")
        verts, faces = [], []
        for tri in tris:
            p = [(c[0][0] * k, c[0][1] * k, c[0][2] * k) for c in tri]
            e1 = [p[1][i] - p[0][i] for i in range(3)]
            e2 = [p[2][i] - p[0][i] for i in range(3)]
            cr = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
            n = [sum(c[1][i] for c in tri) for i in range(3)]
            order = (0, 1, 2) if sum(cr[i] * n[i] for i in range(3)) >= 0 else (0, 2, 1)
            base = len(verts)
            for j in order:
                (x, y, z), (nx, ny, nz), (u, v) = p[j], tri[j][1], tri[j][2]
                u = (tx + min(max(u, 0.0), 1.0) * TILE) / aw
                v = (ty + (1.0 - min(max(v, 0.0), 1.0)) * TILE) / ah
                verts.append(f"v {fmt(x)} {fmt(y)} {fmt(z)} {fmt(nx)} {fmt(ny)} {fmt(nz)} {u:.5f} {v:.5f}")
            faces.append(f"f {base} {base + 1} {base + 2}")
        lines += verts + faces
        total += len(faces)
    os.makedirs(args.out, exist_ok=True)
    png_write(os.path.join(args.out, "trees.png"), aw, ah, atlas)
    with open(os.path.join(args.out, "trees.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{len(names)} models, {total} triangles, atlas {aw}x{ah}", file=sys.stderr)


if __name__ == "__main__":
    main()
