import os
import shutil
import struct
import sys
import zlib

import bpy
import numpy as np
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACK = os.path.join(ROOT, "Source", "assets", "pack", "ps2_industry", "model")
BLEND = os.path.join(ROOT, "mds", "Models", "blend")
PREVIEW = os.path.join(ROOT, "mds", "Models", "preview")

PI = np.pi


class Mesh:
    def __init__(self):
        self.faces = []

    def tris(self):
        return sum(len(p) - 2 for p, _, _ in self.faces)


def nrm(v):
    v = np.array(v, float)
    l = np.linalg.norm(v)
    return v / l if l > 1e-9 else v


def P(m, pts, uv, n, vn=None):
    a = np.array(pts[1], float) - np.array(pts[0], float)
    b = np.array(pts[2], float) - np.array(pts[1], float)
    if np.dot(np.cross(a, b), n) < 0:
        pts = pts[::-1]
        uv = uv[::-1]
        vn = vn[::-1] if vn is not None else None
    m.faces.append((list(pts), list(uv), vn))


def Q(m, pts, reg, n, u0=0.0, u1=1.0, v0=0.0, v1=1.0, vn=None):
    x, y, w, h = reg
    uv = [(x + w * u0, y + h * (1 - v0)), (x + w * u1, y + h * (1 - v0)), (x + w * u1, y + h * (1 - v1)), (x + w * u0, y + h * (1 - v1))]
    P(m, pts, uv, n, vn)


def flat(m, pts, reg, n):
    x, y, w, h = reg
    c = [(x + 2, y + 2), (x + w - 2, y + 2), (x + w - 2, y + h - 2), (x + 2, y + h - 2)]
    P(m, pts, c[: len(pts)], n)


def planar(m, pts, reg, n, a_of, b_of, a0, a1, b0, b1):
    x, y, w, h = reg
    uv = [(x + w * (a_of(p) - a0) / (a1 - a0), y + h * (1 - (b_of(p) - b0) / (b1 - b0))) for p in pts]
    P(m, pts, uv, n)


def sel(r):
    return (r[0], r[1:]) if len(r) == 5 else (r, (0.0, 1.0, 0.0, 1.0))


def box(m, x0, x1, y0, y1, z0, z1, regs):
    faces = {
        "pz": ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        "nz": ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
        "px": ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
        "nx": ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        "py": ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
        "ny": ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
    }
    for k, r in regs.items():
        pts, n = faces[k]
        reg, f = sel(r)
        Q(m, pts, reg, n, *f)


def boxall(m, x0, x1, y0, y1, z0, z1, reg, skip=()):
    box(m, x0, x1, y0, y1, z0, z1, {k: reg for k in ("pz", "nz", "px", "nx", "py", "ny") if k not in skip})


def ring(m, cx, cz, rb, rt, y0, y1, n, reg, rot=0.0, urep=1, inward=False, smooth=True, v0=0.0, v1=1.0):
    per = n // urep
    sl = (rb - rt) / (y1 - y0)
    for i in range(n):
        a0 = rot + 2 * PI * i / n
        a1 = rot + 2 * PI * (i + 1) / n
        am = (a0 + a1) / 2
        pts = [
            (cx + rb * np.sin(a0), y0, cz + rb * np.cos(a0)),
            (cx + rb * np.sin(a1), y0, cz + rb * np.cos(a1)),
            (cx + rt * np.sin(a1), y1, cz + rt * np.cos(a1)),
            (cx + rt * np.sin(a0), y1, cz + rt * np.cos(a0)),
        ]
        s = -1 if inward else 1
        n0 = nrm((s * np.sin(a0), s * sl, s * np.cos(a0)))
        n1 = nrm((s * np.sin(a1), s * sl, s * np.cos(a1)))
        nm = (s * np.sin(am), s * sl, s * np.cos(am))
        k = i % per
        Q(m, pts, reg, nm, k / per, (k + 1) / per, v0, v1, vn=[n0, n1, n1, n0] if smooth else None)


def disc_uv(reg, cx, cz, rad, p):
    x, y, w, h = reg
    return (x + w * (0.5 + (p[0] - cx) / (2 * rad)), y + h * (0.5 + (p[2] - cz) / (2 * rad)))


def ring_flat(m, cx, cz, r_in, r_out, y, n, reg, up=True, rot=0.0):
    for i in range(n):
        a0 = rot + 2 * PI * i / n
        a1 = rot + 2 * PI * (i + 1) / n
        pts = [
            (cx + r_out * np.sin(a0), y, cz + r_out * np.cos(a0)),
            (cx + r_out * np.sin(a1), y, cz + r_out * np.cos(a1)),
            (cx + r_in * np.sin(a1), y, cz + r_in * np.cos(a1)),
            (cx + r_in * np.sin(a0), y, cz + r_in * np.cos(a0)),
        ]
        P(m, pts, [disc_uv(reg, cx, cz, r_out, p) for p in pts], (0, 1 if up else -1, 0))


def fan(m, cx, cz, r, y, yc, n, reg, rot=0.0, up=True):
    c = (cx, yc, cz)
    for i in range(n):
        a0 = rot + 2 * PI * i / n
        a1 = rot + 2 * PI * (i + 1) / n
        pts = [(cx + r * np.sin(a0), y, cz + r * np.cos(a0)), (cx + r * np.sin(a1), y, cz + r * np.cos(a1)), c]
        P(m, pts, [disc_uv(reg, cx, cz, r, p) for p in pts], (0, 1 if up else -1, 0))


def cone(m, cx, cz, r, y0, y1, n, reg, rot=0.0, urep=1):
    x, y, w, h = reg
    per = n // urep
    hh = y1 - y0
    for i in range(n):
        a0 = rot + 2 * PI * i / n
        a1 = rot + 2 * PI * (i + 1) / n
        am = (a0 + a1) / 2
        k = i % per
        u0, u1 = x + w * k / per, x + w * (k + 1) / per
        pts = [(cx + r * np.sin(a0), y0, cz + r * np.cos(a0)), (cx + r * np.sin(a1), y0, cz + r * np.cos(a1)), (cx, y1, cz)]
        uv = [(u0, y + h - 1), (u1, y + h - 1), ((u0 + u1) / 2, y + 1)]
        n0 = nrm((hh * np.sin(a0), r, hh * np.cos(a0)))
        n1 = nrm((hh * np.sin(a1), r, hh * np.cos(a1)))
        nc = nrm((hh * np.sin(am), r, hh * np.cos(am)))
        P(m, pts, uv, nc, [n0, n1, nc])


def cyl(m, p0, p1, r, n, reg, caps=(True, True), r1=None, inward=False):
    p0 = np.array(p0, float)
    p1 = np.array(p1, float)
    u = nrm(p1 - p0)
    ref = np.array([0, 1, 0.0]) if abs(u[1]) < 0.9 else np.array([1.0, 0, 0])
    s = nrm(np.cross(u, ref))
    t = np.cross(u, s)
    r1 = r if r1 is None else r1
    for i in range(n):
        a0 = 2 * PI * i / n
        a1 = 2 * PI * (i + 1) / n
        d0 = np.cos(a0) * s + np.sin(a0) * t
        d1 = np.cos(a1) * s + np.sin(a1) * t
        pts = [tuple(p0 + r * d0), tuple(p0 + r * d1), tuple(p1 + r1 * d1), tuple(p1 + r1 * d0)]
        sg = -1 if inward else 1
        Q(m, pts, reg, sg * (d0 + d1), i / n, (i + 1) / n, vn=[tuple(sg * d0), tuple(sg * d1), tuple(sg * d1), tuple(sg * d0)])
        x, y, w, h = reg
        c = (x + w / 2, y + h / 2)
        if caps[0]:
            P(m, [tuple(p0 + r * d0), tuple(p0 + r * d1), tuple(p0)], [c, c, c], -u)
        if caps[1]:
            P(m, [tuple(p1 + r1 * d0), tuple(p1 + r1 * d1), tuple(p1)], [c, c, c], u)


def stairs(m, x0, y0, x1, y1, z0, z1, steps, tread, riser, side, thick=0.16):
    dx = (x1 - x0) / steps
    dy = (y1 - y0) / steps
    sg = 1 if dx > 0 else -1
    for i in range(steps):
        xa = x0 + i * dx
        xb = xa + dx
        yt = y0 + (i + 1) * dy
        Q(m, [(xa, yt, z1), (xb, yt, z1), (xb, yt, z0), (xa, yt, z0)], tread, (0, 1, 0))
        Q(m, [(xa, yt - dy, z0), (xa, yt - dy, z1), (xa, yt, z1), (xa, yt, z0)], riser, (-sg, 0, 0))
        yu0 = y0 + i * dy - thick
        yu1 = yu0 + dy
        for z, nz in ((z0, -1), (z1, 1)):
            Q(m, [(xa, yu0, z), (xb, yu1, z), (xb, yt, z), (xa, yt, z)], side, (0, 0, nz))
    Q(m, [(x0, y0 - thick, z0), (x1, y1 - thick, z0), (x1, y1 - thick, z1), (x0, y0 - thick, z1)], side, (abs(dy) * sg, -abs(dx), 0))


def vnoise(h, w, cell, rng):
    gh, gw = h // cell + 3, w // cell + 3
    g = rng.random((gh, gw))
    ys = np.arange(h) / cell
    xs = np.arange(w) / cell
    y0, x0 = ys.astype(int), xs.astype(int)
    fy = (ys - y0)[:, None]
    fx = (xs - x0)[None, :]
    fy = fy * fy * (3 - 2 * fy)
    fx = fx * fx * (3 - 2 * fx)
    a = g[y0][:, x0]
    b = g[y0][:, x0 + 1]
    c = g[y0 + 1][:, x0]
    d = g[y0 + 1][:, x0 + 1]
    return a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy


def fbm(h, w, rng, cell=24, octs=3):
    out = np.zeros((h, w))
    amp, tot = 1.0, 0.0
    for _ in range(octs):
        out += amp * vnoise(h, w, max(2, cell), rng)
        tot += amp
        amp *= 0.5
        cell //= 2
    return out / tot


def tex(w, h, col):
    return np.zeros((h, w, 3), float) + col


def V(a, r):
    x, y, w, h = r
    return a[y : y + h, x : x + w]


def solid(a, r, col, rng, k=0.1, cell=20):
    s = V(a, r)
    h, w = s.shape[:2]
    s[:] = np.array(col, float) * (1 + (fbm(h, w, rng, cell) - 0.5) * 2 * k)[..., None]


def rect(a, x, y, w, h, col):
    a[y : y + h, x : x + w] = col


def streaks(a, r, rng, k=0.25, length=1.0):
    s = V(a, r)
    h, w = s.shape[:2]
    c = vnoise(1, w, 3, rng)[0] if False else rng.random(w)
    c = np.convolve(c, np.ones(3) / 3, mode="same")
    yy = np.linspace(0, 1, h)[:, None]
    f = 1 - k * (c[None, :] > 0.55) * (1 - np.exp(-yy * 3 / length)) * (0.4 + 0.6 * c[None, :])
    s *= f[..., None]


def grime_bottom(a, r, k=0.3):
    s = V(a, r)
    h = s.shape[0]
    yy = np.linspace(0, 1, h)[:, None, None]
    s *= 1 - k * yy**2.5


def ao(a, r, px=3, k=0.35):
    s = V(a, r)
    h, w = s.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    s *= (1 - k * np.clip(1 - d / px, 0, 1))[..., None]


def brick(a, r, base, mortar, rng, bw=10, bh=4, tone=0.12, dirt=0.18):
    x, y, w, h = r
    yy, xx = np.mgrid[0:h, 0:w]
    row = yy // bh
    xs = xx + (row % 2) * (bw // 2)
    col = xs // bw
    t = (((row * 73856093) ^ (col * 19349663)) % 251) / 251.0 - 0.5
    lx, ly = xs % bw, yy % bh
    out = np.array(base, float)[None, None, :] * (1 + t * tone * 2)[..., None]
    out = out * (1 + 0.14 * (ly == 1) - 0.22 * (ly == bh - 1) - 0.08 * (lx == bw - 1))[..., None]
    mm = (ly == 0) | (lx == 0)
    out[mm] = np.array(mortar, float)
    out *= (1 + (fbm(h, w, rng, 18) - 0.5) * 2 * dirt)[..., None]
    a[y : y + h, x : x + w] = out


def corrug(a, r, col, rng, period=6, vertical=True, depth=0.2, k=0.08):
    x, y, w, h = r
    idx = np.arange(w if vertical else h)
    sh = 1 + depth * np.sin(idx * 2 * PI / period)
    s = np.array(col, float)[None, None, :] * (sh[None, :, None] if vertical else sh[:, None, None])
    s = s * (1 + (fbm(h, w, rng, 22) - 0.5) * 2 * k)[..., None]
    a[y : y + h, x : x + w] = s


def window(a, x, y, w, h, frame=(205, 202, 192), panes=2, rows=2):
    a[y : y + h, x : x + w] = frame
    iw, ih = w - 4, h - 4
    gl = a[y + 2 : y + 2 + ih, x + 2 : x + 2 + iw]
    t = np.linspace(0, 1, ih)[:, None, None]
    gl[:] = np.array((34, 54, 70)) * (1 - t) + np.array((120, 150, 165)) * t
    yy, xx = np.mgrid[0:ih, 0:iw]
    d = (xx + yy * 0.7) % (iw * 1.1)
    gl[(d > iw * 0.25) & (d < iw * 0.42)] *= 1.18
    gl[:3] *= 0.6
    gl[:, :2] *= 0.75
    for k in range(1, panes):
        xm = x + 2 + iw * k // panes
        a[y + 2 : y + h - 2, xm - 1 : xm + 1] = frame
    for k in range(1, rows):
        ym = y + 2 + ih * k // rows
        a[ym - 1 : ym + 1, x + 2 : x + w - 2] = frame
    if y + h + 2 <= a.shape[0]:
        a[y + h : y + h + 2, x : x + w] *= 0.72


def finish(a):
    h, w, _ = a.shape
    rng = np.random.default_rng(99)
    v = a + rng.normal(0, 1.2, (h, w, 1))
    return np.clip(v, 0, 255).astype(np.uint8)


def write_png(path, arr):
    h, w, _ = arr.shape
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(h))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def conc(a, r, rng, col=(150, 146, 136), seams=None):
    solid(a, r, col, rng, 0.14, 26)
    x, y, w, h = r
    for sx in seams or []:
        a[y : y + h, x + sx] *= 0.7
    streaks(a, r, rng, 0.3)
    ao(a, r, 2, 0.25)


def steel(a, r, rng, col=(84, 90, 96), bolts=True):
    solid(a, r, col, rng, 0.1, 14)
    x, y, w, h = r
    if bolts:
        for bx in range(4, w - 2, 10):
            a[y + 3 : y + 5, x + bx : x + bx + 2] = np.array(col) * 1.5
            a[y + h - 5 : y + h - 3, x + bx : x + bx + 2] = np.array(col) * 1.5
    ao(a, r, 2, 0.3)


def ladder_tex(a, r, rows):
    x, y, w, h = r
    a[y : y + h, x : x + w] = (52, 54, 56)
    a[y : y + h, x : x + 5] = (150, 138, 90)
    a[y : y + h, x + w - 5 : x + w] = (150, 138, 90)
    for k in range(rows):
        yy = y + int(h * (k + 0.5) / rows)
        a[yy - 1 : yy + 1, x + 5 : x + w - 5] = (150, 138, 90)


def model_hall():
    W, D, wall, teeth, rise = 15.0, 10.0, 7.0, 4, 2.5
    a = tex(512, 512, (140, 90, 66))
    rng = np.random.default_rng(4)
    R = dict(win=(0, 0, 64, 112), gate=(64, 0, 64, 112), door=(128, 0, 64, 112), blank=(192, 0, 64, 112), pil=(256, 0, 32, 112), conc=(288, 0, 32, 112), roof=(320, 0, 128, 96), glass=(0, 112, 128, 40), vent=(128, 112, 64, 64), can=(192, 112, 64, 64), steel=(256, 112, 64, 64))
    BR, MO = (146, 84, 62), (160, 150, 134)
    for k in ("win", "gate", "door", "blank"):
        brick(a, R[k], BR, MO, rng, 10, 4)
        x, y, w, h = R[k]
        conc(a, (x, y + 96, w, 16), rng, (130, 126, 118))
        a[y + 94 : y + 96, x : x + w] *= 0.6
        a[y : y + 6, x : x + w] *= 0.75
        if k != "blank":
            window(a, x + 4, y + 14, w - 8, 26, panes=3, rows=2)
    gx, gy = R["gate"][0], R["gate"][1]
    rect(a, gx + 6, gy + 44, 52, 66, (150, 146, 136))
    gd = V(a, (gx + 8, gy + 46, 48, 64))
    gd[:] = (92, 108, 84)
    for yy in range(0, 64, 3):
        gd[yy] *= 0.78
        gd[yy + 1 : yy + 2] *= 1.1
    gd[:] *= (1 + (fbm(64, 48, rng, 8) - 0.5) * 0.3)[..., None]
    rect(a, gx + 30, gy + 108, 4, 2, (30, 30, 30))
    dx, dy = R["door"][0], R["door"][1]
    rect(a, dx + 22, dy + 62, 20, 48, (150, 146, 136))
    rect(a, dx + 24, dy + 64, 16, 46, (70, 80, 84))
    rect(a, dx + 36, dy + 88, 2, 3, (200, 190, 120))
    for k in ("win", "gate", "door", "blank"):
        streaks(a, R[k], rng, 0.35, 0.8)
    conc(a, R["pil"], rng, (150, 146, 136))
    conc(a, R["conc"], rng, (140, 136, 126))
    corrug(a, R["roof"], (112, 106, 98), rng, 8, True, 0.22)
    for _ in range(18):
        px, py = int(rng.integers(0, 110)), int(rng.integers(4, 90))
        pw, ph = int(rng.integers(6, 18)), int(rng.integers(4, 12))
        blob = fbm(ph, pw, rng, 4)[..., None]
        s = a[py : py + ph, 320 + px : 320 + px + pw]
        s[:] = s * (1 - blob) + np.array((120, 70, 50)) * blob
    streaks(a, R["roof"], rng, 0.3)
    gl = V(a, R["glass"])
    gl[:] = (150, 148, 140)
    for px in range(3, 125, 12):
        t = np.linspace(0, 1, 34)[:, None, None]
        a[114:148, px : px + 10] = np.array((34, 56, 72)) * (1 - t) + np.array((126, 156, 168)) * t
        a[114:118, px : px + 10] *= 0.7
    corrug(a, R["vent"], (110, 70, 54), rng, 6, False, 0.25)
    steel(a, R["can"], rng, (66, 70, 74), False)
    steel(a, R["steel"], rng, (92, 98, 104))
    m = Mesh()
    bw = 30.0 / 8
    for k in range(8):
        x0 = -W + k * bw
        reg = R["gate"] if k in (2, 5) else R["win"]
        Q(m, [(x0, 0, D), (x0 + bw, 0, D), (x0 + bw, wall, D), (x0, wall, D)], reg, (0, 0, 1))
        rg = R["door"] if k == 3 else R["win"]
        Q(m, [(x0 + bw, 0, -D), (x0, 0, -D), (x0, wall, -D), (x0 + bw, wall, -D)], rg, (0, 0, -1))
        if k not in (2, 5):
            box(m, x0 + 0.15, x0 + bw - 0.15, 4.35, 4.5, D, D + 0.14, {"pz": R["conc"], "px": R["conc"], "nx": R["conc"], "py": R["conc"], "ny": R["conc"]})
        if k != 3:
            box(m, x0 + 0.15, x0 + bw - 0.15, 4.35, 4.5, -D - 0.14, -D, {"nz": R["conc"], "px": R["conc"], "nx": R["conc"], "py": R["conc"], "ny": R["conc"]})
    sw = 20.0 / 5
    for i in range(5):
        z0 = -D + i * sw
        for sx, sg in ((W, 1), (-W, -1)):
            pts = [(sx, 0, z0 + sw), (sx, 0, z0), (sx, wall, z0), (sx, wall, z0 + sw)] if sg > 0 else [(sx, 0, z0), (sx, 0, z0 + sw), (sx, wall, z0 + sw), (sx, wall, z0)]
            Q(m, pts, R["win"], (sg, 0, 0))
            box(m, min(sx, sx + sg * 0.14), max(sx, sx + sg * 0.14), 4.35, 4.5, z0 + 0.15, z0 + sw - 0.15, {"px" if sg > 0 else "nx": R["conc"], "py": R["conc"], "ny": R["conc"], "pz": R["conc"], "nz": R["conc"]})
    for k in range(9):
        px_ = -W + k * bw
        box(m, px_ - 0.22, px_ + 0.22, 0, wall, D, D + 0.3, {"pz": R["pil"], "px": R["pil"], "nx": R["pil"], "py": R["pil"]})
        box(m, px_ - 0.22, px_ + 0.22, 0, wall, -D - 0.3, -D, {"nz": R["pil"], "px": R["pil"], "nx": R["pil"], "py": R["pil"]})
    for k in range(1, 5):
        pz_ = -D + k * sw
        for sx, sg in ((W, 1), (-W, -1)):
            x0, x1 = (sx, sx + 0.3) if sg > 0 else (sx - 0.3, sx)
            box(m, x0, x1, 0, wall, pz_ - 0.22, pz_ + 0.22, {"px" if sg > 0 else "nx": R["pil"], "pz": R["pil"], "nz": R["pil"], "py": R["pil"]})
    cc = R["conc"]
    box(m, -W - 0.1, W + 0.1, 6.65, wall, D, D + 0.32, {"pz": cc, "py": cc, "ny": cc})
    box(m, -W - 0.1, W + 0.1, 6.65, wall, -D - 0.32, -D, {"nz": cc, "py": cc, "ny": cc})
    box(m, W, W + 0.32, 6.65, wall, -D, D, {"px": cc, "py": cc, "ny": cc})
    box(m, -W - 0.32, -W, 6.65, wall, -D, D, {"nx": cc, "py": cc, "ny": cc})
    for gxc in (-5.625, 5.625):
        box(m, gxc - 2.0, gxc + 2.0, 4.45, 4.57, D, D + 1.5, {"pz": R["can"], "px": R["can"], "nx": R["can"], "py": R["can"], "ny": R["can"]})
        for ex in (-1.9, 1.9):
            cyl(m, (gxc + ex, 4.45, D + 1.4), (gxc + ex, 4.0, D + 0.3), 0.03, 6, R["steel"], (False, False))
    sg_ = 7.5
    for i in range(teeth):
        z0, z1 = -D + i * 2 * D / teeth, -D + (i + 1) * 2 * D / teeth
        hi = wall + rise
        for s in range(4):
            xa, xb = -W + s * 7.5, -W + (s + 1) * 7.5
            Q(m, [(xa, wall, z0), (xb, wall, z0), (xb, hi, z1), (xa, hi, z1)], R["roof"], (0, 1, -0.5))
            Q(m, [(xa, wall, z1), (xb, wall, z1), (xb, hi, z1), (xa, hi, z1)], R["glass"], (0, 0, 1))
            box(m, xb - 0.04, xb + 0.04, wall, hi, z1, z1 + 0.06, {"pz": R["steel"], "px": R["steel"], "nx": R["steel"]})
        box(m, -W, W, hi - 0.08, hi + 0.02, z1, z1 + 0.15, {"pz": R["steel"], "py": R["steel"]})
        for sx, sgn in ((W, 1), (-W, -1)):
            flat(m, [(sx, wall, z0), (sx, wall, z1), (sx, hi, z1)], R["blank"], (sgn, 0, 0))

    def turbine(x, z, y):
        boxall(m, x - 0.6, x + 0.6, y - 0.25, y + 0.2, z - 0.6, z + 0.6, R["steel"], ("ny",))
        cyl(m, (x, y + 0.2, z), (x, y + 0.6, z), 0.3, 12, R["steel"], (False, False))
        ring(m, x, z, 0.5, 0.5, y + 0.6, y + 1.05, 12, R["vent"])
        ring_flat(m, x, z, 0.3, 0.5, y + 0.6, 12, R["vent"], False)
        ring(m, x, z, 0.5, 0.18, y + 1.05, y + 1.3, 12, R["vent"], smooth=False)
        fan(m, x, z, 0.18, y + 1.3, y + 1.36, 12, R["vent"])

    turbine(-8.0, -2.5, wall + rise * 0.5)
    turbine(8.0, 2.5, wall + rise * 0.5)
    for vx, ti in ((-8.0, 0), (8.0, 3)):
        zc = -D + (ti + 0.5) * 2 * D / teeth
        yb = wall + rise * 0.5
        boxall(m, vx - 0.8, vx + 0.8, yb - 0.1, yb + 0.9, zc - 0.4, zc + 0.4, R["vent"], ("ny",))
    for px_ in (-7.5, 7.5):
        cyl(m, (px_ + 0.5, 0.0, D + 0.4), (px_ + 0.5, 6.7, D + 0.4), 0.07, 8, R["steel"], (False, True))
    return m, a, 512


def model_warehouse():
    L, D, w, rg = 12.0, 6.0, 5.0, 7.0
    rh, rd = 1.1, 2.5
    a = tex(512, 512, (150, 150, 140))
    rng = np.random.default_rng(5)
    R = dict(wall=(0, 0, 64, 80), dock=(64, 0, 64, 80), gable=(0, 80, 192, 112), roof=(192, 0, 64, 112), ramp=(256, 0, 128, 64), rside=(384, 0, 128, 32), bump=(384, 32, 64, 32), can=(256, 64, 128, 64), crate=(256, 128, 64, 64), pallet=(320, 128, 64, 64), post=(384, 64, 32, 64), conc=(416, 64, 64, 64))
    for k in ("wall", "dock"):
        x, y, ww, hh = R[k]
        corrug(a, (x, y, ww, hh), (150, 160, 150), rng, 6, True, 0.2)
        conc(a, (x, y + 64, ww, 16), rng, (136, 132, 124))
        a[y + 63 : y + 64, x : x + ww] *= 0.6
        window(a, x + 8, y + 8, 48, 14, panes=4, rows=1)
        streaks(a, (x, y, ww, hh), rng, 0.4, 0.8)
    x, y = R["dock"][0], R["dock"][1]
    rect(a, x + 6, y + 28, 52, 36, (60, 62, 64))
    dd = V(a, (x + 9, y + 30, 46, 34))
    dd[:] = (176, 168, 150)
    for yy in range(0, 34, 3):
        dd[yy] *= 0.78
    rect(a, x + 6, y + 62, 52, 2, (200, 180, 40))
    corrug(a, R["gable"], (150, 160, 150), rng, 6, True, 0.2)
    window(a, 74, 116, 44, 20, panes=6, rows=3)
    streaks(a, R["gable"], rng, 0.4, 0.8)
    conc(a, (0, 80 + 98, 192, 14), rng, (136, 132, 124))
    corrug(a, R["roof"], (112, 70, 56), rng, 8, True, 0.26, 0.2)
    streaks(a, R["roof"], rng, 0.35)
    conc(a, R["ramp"], rng, (146, 142, 132))
    rect(a, 256, 0, 128, 3, (210, 180, 40))
    conc(a, R["rside"], rng, (120, 116, 108))
    solid(a, R["bump"], (30, 30, 32), rng, 0.15, 6)
    steel(a, R["can"], rng, (74, 80, 84), False)
    solid(a, R["crate"], (150, 112, 72), rng, 0.14, 8)
    for yy in range(128, 192, 16):
        a[yy : yy + 2, 256:320] *= 0.6
    a[128:192, 256:258] *= 0.6
    a[128:192, 318:320] *= 0.6
    solid(a, R["pallet"], (160, 124, 82), rng, 0.14, 6)
    for yy in range(128, 192, 12):
        a[yy : yy + 2, 320:384] *= 0.55
    solid(a, R["post"], (200, 170, 40), rng, 0.1, 8)
    streaks(a, R["post"], rng, 0.2)
    conc(a, R["conc"], rng)
    m = Mesh()
    bw = 24.0 / 6
    for k in range(6):
        x0 = -L + k * bw
        reg = R["dock"] if k in (1, 3, 4) else R["wall"]
        Q(m, [(x0, 0, D), (x0 + bw, 0, D), (x0 + bw, w, D), (x0, w, D)], reg, (0, 0, 1))
        Q(m, [(x0 + bw, 0, -D), (x0, 0, -D), (x0, w, -D), (x0 + bw, w, -D)], R["wall"], (0, 0, -1))
    for sx, sg in ((L, 1), (-L, -1)):
        pts = [(sx, 0, D), (sx, 0, -D), (sx, w, -D), (sx, rg, 0), (sx, w, D)] if sg > 0 else [(sx, 0, -D), (sx, 0, D), (sx, w, D), (sx, rg, 0), (sx, w, -D)]
        planar(m, pts, R["gable"], (sg, 0, 0), lambda p, s=sg: -s * p[2], lambda p: p[1], -D, D, 0, rg)
    slope = np.hypot(D, rg - w)
    for k in range(6):
        xa, xb = -L + k * bw, -L + (k + 1) * bw
        Q(m, [(xa, w - 0.05, D + 0.2), (xb, w - 0.05, D + 0.2), (xb, rg, 0), (xa, rg, 0)], R["roof"], (0, 1, 1))
        Q(m, [(xb, w - 0.05, -D - 0.2), (xa, w - 0.05, -D - 0.2), (xa, rg, 0), (xb, rg, 0)], R["roof"], (0, 1, -1))
    boxall(m, -L - 0.1, L + 0.1, rg - 0.05, rg + 0.1, -0.2, 0.2, R["can"], ("ny",))
    for sgn in (1, -1):
        box(m, -L - 0.1, L + 0.1, w - 0.15, w + 0.02, sgn * (D + 0.2) - 0.1, sgn * (D + 0.2) + 0.1, {"pz": R["can"], "nz": R["can"], "py": R["can"], "ny": R["can"]})
    box(m, -L, L, 0, rh, D, D + rd, {"pz": R["rside"], "px": R["rside"], "nx": R["rside"], "py": R["ramp"]})
    for k in range(8):
        bx = -L + 1.5 + k * 3.0
        boxall(m, bx - 0.4, bx + 0.4, 0.25, 0.7, D + rd, D + rd + 0.15, R["bump"], ("ny",))
    stairs(m, -L - 0.3, 0.12, -L - 2.5, rh, D + 0.1, D + 1.3, 5, R["ramp"], R["rside"], R["rside"], 0.12)
    cy = 4.0
    box(m, -L, L, cy, cy + 0.15, D, D + rd + 0.6, {"pz": R["can"], "px": R["can"], "nx": R["can"], "py": R["can"], "ny": R["can"]})
    for px_ in (-L + 0.3, -6.0, 0.0, 6.0, L - 0.3):
        boxall(m, px_ - 0.1, px_ + 0.1, rh, cy, D + rd + 0.3, D + rd + 0.5, R["post"], ("ny",))
    for px_ in (-L + 0.2, -6.0, 0.0, 6.0, L - 0.2):
        box(m, px_ - 0.2, px_ + 0.2, 0, w, D, D + 0.25, {"pz": R["conc"], "px": R["conc"], "nx": R["conc"], "py": R["conc"]})
    boxall(m, -9.0, -7.4, rh, rh + 1.1, D + 0.6, D + 1.7, R["crate"], ("ny",))
    boxall(m, -7.0, -5.4, rh, rh + 0.6, D + 0.7, D + 1.9, R["pallet"], ("ny",))
    boxall(m, -7.0, -5.4, rh + 0.6, rh + 1.5, D + 0.7, D + 1.9, R["crate"], ("ny",))
    boxall(m, 3.5, 5.1, rh, rh + 1.2, D + 0.8, D + 1.8, R["crate"], ("ny",))
    for sx in (-1, 1):
        cyl(m, (sx * (L - 1.2), 0.0, D + 0.1), (sx * (L - 1.2), w - 0.2, D + 0.1), 0.06, 8, R["can"], (False, True))
    for vx in (-6.0, 6.0):
        boxall(m, vx - 0.5, vx + 0.5, rg - 0.1, rg + 0.5, -0.5, 0.5, R["can"], ("ny",))
        Q(m, [(vx - 0.6, rg + 0.5, 0.6), (vx + 0.6, rg + 0.5, 0.6), (vx + 0.6, rg + 0.62, -0.6), (vx - 0.6, rg + 0.62, -0.6)], R["can"], (0, 1, 0))
    return m, a, 512


def model_container(variant):
    cols = [(150, 52, 44), (44, 78, 136), (118, 124, 124)]
    a = tex(512, 512, (60, 60, 60))
    rng = np.random.default_rng(6)
    regs = []
    for k, col in enumerate(cols):
        y0 = 170 * k
        side, door, end, roof = (0, y0, 194, 83), (194, y0, 78, 83), (272, y0, 78, 83), (0, y0 + 83, 194, 78)
        for r in (side, end, roof):
            corrug(a, r, col, rng, 6, True, 0.22, 0.12)
        corrug(a, door, col, rng, 6, True, 0.22, 0.12)
        for r in (side, door, end, roof):
            grime_bottom(a, r, 0.35)
            streaks(a, r, rng, 0.35, 0.8)
            ao(a, r, 3, 0.4)
            s = V(a, r)
            h, w = s.shape[:2]
            blob = np.clip(fbm(h, w, rng, 12, 3) - 0.62, 0, 1) * 5
            s[:] = s * (1 - blob[..., None] * 0.8) + np.array((112, 66, 40)) * blob[..., None] * 0.8
        x, y, w, h = side
        rect(a, x + 14, y + 10, 40, 4, (230, 230, 220))
        rect(a, x + 14, y + 16, 24, 3, (230, 230, 220))
        rect(a, x + w - 60, y + 12, 44, 10, (240, 236, 226))
        a[y + h - 6 : y + h - 2, x : x + w] = (60, 56, 52)
        a[y : y + 3, x : x + w] = (70, 64, 60)
        x, y, w, h = door
        a[y : y + h, x + w // 2 - 1 : x + w // 2 + 1] = (24, 24, 24)
        rect(a, x + 8, y + 12, 22, 3, (230, 230, 220))
        a[y + h - 6 : y + h - 2, x : x + w] = (60, 56, 52)
        x, y, w, h = end
        a[y + h - 6 : y + h - 2, x : x + w] = (60, 56, 52)
        regs.append((side, door, end, roof))
    side, door, end, roof = regs[variant]
    steelr = (350, 0, 40, 40)
    steel(a, steelr, rng, (70, 70, 72), False)
    dark = (350, 40, 40, 40)
    solid(a, dark, (40, 40, 42), rng, 0.1, 6)
    m = Mesh()
    hw, hl, hh = 1.22, 3.03, 2.59
    box(m, -hw, hw, 0.0, hh, -hl, hl, {"pz": door, "nz": end, "px": side, "nx": side, "py": roof, "ny": dark})
    for sx in (-1, 1):
        for sz in (-1, 1):
            for sy in (0, 1):
                cx, cz, cy = sx * (hw - 0.08), sz * (hl - 0.08), 0.08 + sy * (hh - 0.16)
                boxall(m, cx - 0.09, cx + 0.09, cy - 0.08, cy + 0.08, cz - 0.09, cz + 0.09, steelr)
    for sz in (-1, 1):
        box(m, -hw, hw, hh - 0.08, hh, sz * hl - (0.0 if sz < 0 else 0.07), sz * hl + (0.07 if sz < 0 else 0), {})
    for x0, rd in ((-1.0, 0), (-0.35, 1), (0.35, 2), (1.0, 3)):
        cyl(m, (x0 * 0.95, 0.12, hl + 0.06), (x0 * 0.95, hh - 0.12, hl + 0.06), 0.022, 6, steelr, (True, True))
        boxall(m, x0 * 0.95 - 0.05, x0 * 0.95 + 0.05, 0.9, 1.0, hl, hl + 0.09, steelr, ("ny", "nz"))
    for yb in (0.35, 1.3, 2.25):
        box(m, -hw + 0.05, -0.02, yb, yb + 0.05, hl, hl + 0.05, {"pz": steelr, "py": steelr, "ny": steelr})
        box(m, 0.02, hw - 0.05, yb, yb + 0.05, hl, hl + 0.05, {"pz": steelr, "py": steelr, "ny": steelr})
    return m, a, 512


def to_blender(p):
    return (p[0], -p[2], p[1])


def newell(pts):
    n = np.zeros(3)
    for i in range(len(pts)):
        a, b = np.array(pts[i], float), np.array(pts[(i + 1) % len(pts)], float)
        n += np.array([(a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]), (a[0] - b[0]) * (a[1] + b[1])])
    return nrm(n)


def build(name, mesh, size, tex_png):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    verts, faces, uvs, normals = [], [], [], []
    for pts, uv, vn in mesh.faces:
        base = len(verts)
        verts += [to_blender(p) for p in pts]
        faces.append(tuple(range(base, base + len(pts))))
        uvs += [(u / size, 1 - v / size) for u, v in uv]
        fn = newell(pts)
        for i in range(len(pts)):
            normals.append(to_blender(nrm(vn[i]) if vn is not None else fn))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    layer = me.uv_layers.new(name="UVMap")
    for i, uv in enumerate(uvs):
        layer.data[i].uv = uv
    for pl in me.polygons:
        pl.use_smooth = True
    me.normals_split_custom_set(normals)
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    img = bpy.data.images.load(tex_png)
    img.name = name + ".png"
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = img
    node.interpolation = "Linear"
    nt.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.9
    for k in ("Specular IOR Level", "Specular"):
        if k in bsdf.inputs:
            bsdf.inputs[k].default_value = 0.1
    me.materials.append(mat)
    img.pack()
    return obj


def report(name, obj):
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    bb = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    xs, ys, zs = [v.x for v in bb], [v.z for v in bb], [-v.y for v in bb]
    print("REPORT %s tris=%d size=%.2f x %.2f x %.2f (x y z) y_min=%.2f" % (name, tris, max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs), min(ys)))
    return max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)


def render(obj, dims, base):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "TEXTURE"
    sc.display.shading.show_cavity = False
    sc.display.render_aa = "8"
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.color = (0.55, 0.65, 0.78)
    sc.render.resolution_x = 640
    sc.render.resolution_y = 480
    cam_d = bpy.data.cameras.new("cam")
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = max(dims[0], dims[1], dims[2]) * 1.25
    cam = bpy.data.objects.new("cam", cam_d)
    sc.collection.objects.link(cam)
    sc.camera = cam
    target = Vector((0, 0, dims[1] / 2))
    d = max(dims) * 2.0
    for tag, off in (("_view", Vector((d * 0.7, -d * 0.8, d * 0.6))), ("_view2", Vector((-d * 0.8, d * 0.7, d * 0.5)))):
        cam.location = target + off
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = base + tag + ".png"
        bpy.ops.render.render(write_still=True)


def export_one(name, mesh, atlas, size, folder):
    os.makedirs(folder, exist_ok=True)
    os.makedirs(BLEND, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    tex_png = os.path.join(folder, name + ".png")
    write_png(tex_png, finish(atlas))
    obj = build(name, mesh, size, tex_png)
    dims = report(name, obj)
    glb = os.path.join(folder, name + ".glb")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", use_selection=True, export_apply=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(BLEND, name + ".blend"), compress=True)
    shutil.copy(glb, os.path.join(PREVIEW, name + ".glb"))
    shutil.copy(tex_png, os.path.join(PREVIEW, name + ".png"))
    render(obj, dims, os.path.join(PREVIEW, name))


MODELS = {
    "c_hall_sawtooth": model_hall,
    "c_warehouse": model_warehouse,
    "c_container20": lambda: model_container(0),
    "c_container20_blue": lambda: model_container(1),
    "c_container20_grey": lambda: model_container(2),
}


def main():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    for name in argv or list(MODELS):
        mesh, atlas, size = MODELS[name]()
        export_one(name, mesh, atlas, size, os.path.join(PACK, name))


if __name__ == "__main__":
    main()
