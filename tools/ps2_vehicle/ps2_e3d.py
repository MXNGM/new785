import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "blender"))
import io_import_e3d as E
from decimate import simplify

CREASE = np.cos(np.radians(50.0))


def chunks_of(data):
    out = []
    o = 8
    end = struct.unpack_from("<I", data, 4)[0]
    while o + 8 <= end:
        cid = data[o:o + 4]
        n = struct.unpack_from("<I", data, o + 4)[0]
        out.append([cid, bytearray(data[o + 8:o + n])])
        o += n
    return out


def smooth_normals(P, tris):
    fn = []
    for a, b, c in tris:
        n = np.cross(P[b] - P[a], P[c] - P[a])
        l = np.linalg.norm(n)
        fn.append(n / l if l > 1e-12 else np.array([0.0, 1.0, 0.0]))
    around = {}
    for ti, t in enumerate(tris):
        for v in t:
            k = (round(P[v][0], 5), round(P[v][1], 5), round(P[v][2], 5))
            around.setdefault(k, []).append(ti)
    corner = []
    for ti, t in enumerate(tris):
        row = []
        for v in t:
            k = (round(P[v][0], 5), round(P[v][1], 5), round(P[v][2], 5))
            acc = np.zeros(3)
            for tj in around[k]:
                if np.dot(fn[ti], fn[tj]) >= CREASE:
                    acc += fn[tj]
            l = np.linalg.norm(acc)
            row.append(acc / l if l > 1e-12 else fn[ti])
        corner.append(row)
    return corner


def convert(src, dst, policy):
    data = open(src, "rb").read()
    model = E.parse_e3d(data)
    ch = chunks_of(data)
    cids = [c[0].decode("latin1") for c in ch]
    vnt = next(i for i, c in enumerate(cids) if c.startswith("VNT"))
    idx = next((i for i, c in enumerate(cids) if c.startswith("IDX")), None)
    sub = next(i for i, c in enumerate(cids) if c.startswith("SUB"))
    if cids[vnt] != "VNT2" or idx is None:
        raise SystemExit(f"{src}: unsupported {cids[vnt]} / no IDX")
    raw = bytes(ch[vnt][1])
    stride = 48
    rec = 256 + 64 * (ord(cids[sub][3]) - ord("0"))
    subblob = ch[sub][1]
    subs = model["subs"]

    new_v = bytearray()
    new_i = []
    before = after = 0
    order = sorted(range(len(subs)), key=lambda i: (subs[i].first_vertex if subs[i].vertex_count > 0 else 1 << 30, i))
    for si in order:
        s = subs[si]
        o = si * rec
        if s.vertex_count <= 0:
            struct.pack_into("<2i", subblob, o + 28, 0, 0)
            struct.pack_into("<2i", subblob, o + 156, 0, 0)
            continue
        first_out = len(new_v) // stride
        vbytes = raw[s.first_vertex * stride:(s.first_vertex + s.vertex_count) * stride]
        if s.type != 4 or s.index_count <= 0:
            new_v += vbytes
            struct.pack_into("<2i", subblob, o + 28, s.vertex_count, first_out)
            struct.pack_into("<2i", subblob, o + 156, 0, len(new_i))
            continue
        p, nrm, uv, tris = E.submodel_geometry(model, s)
        P = np.asarray(p, dtype=np.float64)
        ratio, tol = policy(s, len(tris), float(np.ptp(P, axis=0).max()))
        before += len(tris)
        out_t, extra = simplify(P, uv, tris, ratio, tol) if ratio < 1.0 else (list(tris), [])
        if not out_t:
            out_t, extra = list(tris), []
        nloc = len(P)
        if extra:
            P = np.vstack([P, np.array([P[src] for src, _ in extra])])
        after += len(out_t)
        cn = smooth_normals(P, out_t) if ratio < 1.0 else None
        remap = {}
        local = bytearray()
        ind = []
        for ti, t in enumerate(out_t):
            for k, v in enumerate(t):
                if cn is None:
                    key = (v,)
                else:
                    n = cn[ti][k]
                    key = (v, round(n[0], 3), round(n[1], 3), round(n[2], 3))
                j = remap.get(key)
                if j is None:
                    j = len(remap)
                    remap[key] = j
                    sv = v if v < nloc else extra[v - nloc][0]
                    vb = bytearray(vbytes[sv * stride:(sv + 1) * stride])
                    if v >= nloc:
                        struct.pack_into("<2f", vb, 24, *extra[v - nloc][1])
                    if cn is not None:
                        struct.pack_into("<3f", vb, 12, *map(float, key[1:]))
                    local += vb
                ind.append(j)
        new_v += local
        struct.pack_into("<2i", subblob, o + 28, len(remap), first_out)
        struct.pack_into("<2i", subblob, o + 156, len(ind), len(new_i))
        new_i += ind
    nv = len(new_v) // stride
    fmt, cid = ("H", b"IDX2") if max(new_i, default=0) < 65536 else ("I", b"IDX4")
    ch[vnt][1] = new_v
    ch[idx] = [cid, bytearray(struct.pack(f"<{len(new_i)}{fmt}", *new_i))]
    body = bytearray()
    for c, b in ch:
        body += c + struct.pack("<I", len(b) + 8) + b
    out = b"E3D0" + struct.pack("<I", len(body) + 8) + body
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(out)
    return before, after, nv
