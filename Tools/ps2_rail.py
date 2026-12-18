import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import numpy as np  # noqa: E402

import ps2_buildings as B  # noqa: E402
from ps2_buildings import psolid, pstreaks, pfbm  # noqa: E402
from ps2_industry import PI, Mesh, P, Q, box, boxall, cyl, tex, nrm  # noqa: E402

B.MODEL_DIR = os.path.join(B.ROOT, "Source", "assets", "pack", "ps2_rail", "model")

GLYPH = {
    "S": ["01110", "10001", "10000", "01110", "00001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
}
LENS = [("green", (24, 150, 70)), ("orange_top", (226, 130, 18)), ("red", (190, 24, 26)), ("orange_bottom", (226, 130, 18)), ("white", (226, 228, 222))]
CY = [6.025 - 0.35 * i for i in range(5)]
PT, PB, PW = 6.33, 4.33, 0.594
FRONT = 0.092
R = dict(
    plate=(0, 0, 256, 864), mastw=(256, 0, 256, 256), red=(512, 0, 256, 256), steel=(768, 0, 256, 256), conc=(256, 256, 256, 256),
    grate=(512, 256, 256, 128), blk=(768, 256, 128, 128), tab=(512, 384, 256, 192), hood=(768, 384, 256, 128),
    dwf=(256, 512, 128, 464), jb=(384, 512, 256, 256),
)
LP = dict(green=(640, 512, 128, 128), orange_top=(768, 512, 128, 128), red=(896, 512, 128, 128), orange_bottom=(768, 512, 128, 128), white=(640, 640, 128, 128), blue=(896, 640, 128, 128))


def rrect(x0, x1, y0, y1, r, seg=4):
    pts = []
    for cx, cy, a0 in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180), (x1 - r, y0 + r, 270)):
        for k in range(seg + 1):
            a = np.radians(a0 + 90 * k / seg)
            pts.append((cx + r * np.cos(a), cy + r * np.sin(a)))
    return pts


def rprism(m, pts, z0, z1, front=None, back=None, side=None, bounds=None):
    n = len(pts)
    x0, x1, y0, y1 = bounds
    cx = sum(p[0] for p in pts) / n
    cy = sum(p[1] for p in pts) / n

    def uvf(reg, p, mirror=False):
        x, y, w, h = reg
        u = (p[0] - x0) / (x1 - x0)
        if mirror:
            u = 1 - u
        return (x + w * u, y + h * (1 - (p[1] - y0) / (y1 - y0)))

    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]
        if front:
            P(m, [(a[0], a[1], z1), (b[0], b[1], z1), (cx, cy, z1)], [uvf(front, a), uvf(front, b), uvf(front, (cx, cy))], (0, 0, 1))
        if back:
            P(m, [(a[0], a[1], z0), (b[0], b[1], z0), (cx, cy, z0)], [uvf(back, a, True), uvf(back, b, True), uvf(back, (cx, cy), True)], (0, 0, -1))
    if side:
        en = []
        for i in range(n):
            a, b = pts[i], pts[(i + 1) % n]
            en.append(nrm((b[1] - a[1], -(b[0] - a[0]))))
        x, y, w, h = side
        for i in range(n):
            a, b = pts[i], pts[(i + 1) % n]
            vs = []
            for jn in (en[i - 1], en[(i + 1) % n]):
                e = en[i]
                vs.append(nrm(e + jn) if np.dot(e, jn) > 0.7 else e)
            v0, v1 = vs
            P(m, [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], [(x, y + h), (x + w, y + h), (x + w, y), (x, y)], (en[i][0], en[i][1], 0),
              [(v0[0], v0[1], 0), (v1[0], v1[1], 0), (v1[0], v1[1], 0), (v0[0], v0[1], 0)])


def collar(m, cx, cy, z0, r_in, r_out, depth, reg, n=24):
    x, y, w, h = reg
    uv = [(x + 2, y + h - 2), (x + w - 2, y + h - 2), (x + w - 2, y + 2), (x + 2, y + 2)]
    for i in range(n):
        a0, a1 = 2 * PI * i / n, 2 * PI * (i + 1) / n
        c0, s0, c1, s1 = np.cos(a0), np.sin(a0), np.cos(a1), np.sin(a1)
        P(m, [(cx + r_out * c0, cy + r_out * s0, z0), (cx + r_out * c1, cy + r_out * s1, z0), (cx + r_out * c1, cy + r_out * s1, z0 + depth), (cx + r_out * c0, cy + r_out * s0, z0 + depth)], uv, (c0 + c1, s0 + s1, 0), [(c0, s0, 0), (c1, s1, 0), (c1, s1, 0), (c0, s0, 0)])
        P(m, [(cx + r_out * c0, cy + r_out * s0, z0 + depth), (cx + r_out * c1, cy + r_out * s1, z0 + depth), (cx + r_in * c1, cy + r_in * s1, z0 + depth), (cx + r_in * c0, cy + r_in * s0, z0 + depth)], uv, (0, 0, 1))
        P(m, [(cx + r_in * c0, cy + r_in * s0, z0), (cx + r_in * c1, cy + r_in * s1, z0), (cx + r_in * c1, cy + r_in * s1, z0 + depth), (cx + r_in * c0, cy + r_in * s0, z0 + depth)], uv, (-(c0 + c1), -(s0 + s1), 0), [(-c0, -s0, 0), (-c1, -s1, 0), (-c1, -s1, 0), (-c0, -s0, 0)])


def dome(m, cx, cy, z, r, n, reg, bulge):
    x, y, w, h = reg
    Rs = (r * r + bulge * bulge) / (2 * bulge)
    zc = z + bulge - Rs
    prof = []
    for k in range(4):
        rr = r * (1 - k / 3.0) if k < 3 else 0.0
        prof.append((rr, zc + np.sqrt(max(Rs * Rs - rr * rr, 0.0))))

    def vtx(rr, zz, a):
        nn = nrm((rr * np.cos(a), rr * np.sin(a), zz - zc))
        uv = (x + w / 2 + (w / 2 - 1) * (rr / r) * np.cos(a), y + h / 2 - (h / 2 - 1) * (rr / r) * np.sin(a))
        return (cx + rr * np.cos(a), cy + rr * np.sin(a), zz), uv, nn

    for k in range(3):
        for i in range(n):
            a0, a1 = 2 * PI * i / n, 2 * PI * (i + 1) / n
            v = [vtx(prof[k][0], prof[k][1], a0), vtx(prof[k][0], prof[k][1], a1), vtx(prof[k + 1][0], prof[k + 1][1], a1), vtx(prof[k + 1][0], prof[k + 1][1], a0)]
            if k == 2:
                v = v[:3]
            P(m, [t[0] for t in v], [t[1] for t in v], (0, 0, 1), [t[2] for t in v])


def hood(m, cx, cy, z0, length, r, reg, n=16, a0=-0.4, a1=PI + 0.4, th=0.007):
    x, y, w, h = reg
    uv4 = [(x + 2, y + 2), (x + w - 2, y + 2), (x + w - 2, y + h - 2), (x + 2, y + h - 2)]
    for i in range(n):
        t0 = a0 + (a1 - a0) * i / n
        t1 = a0 + (a1 - a0) * (i + 1) / n
        c0, s0, c1, s1 = np.cos(t0), np.sin(t0), np.cos(t1), np.sin(t1)
        for rr, sg in ((r, 1), (r - th, -1)):
            pts = [(cx + rr * c0, cy + rr * s0, z0), (cx + rr * c1, cy + rr * s1, z0), (cx + rr * c1, cy + rr * s1, z0 + length), (cx + rr * c0, cy + rr * s0, z0 + length)]
            P(m, pts, uv4, (sg * (c0 + c1), sg * (s0 + s1), 0), [(sg * c0, sg * s0, 0), (sg * c1, sg * s1, 0), (sg * c1, sg * s1, 0), (sg * c0, sg * s0, 0)])
        pts = [(cx + r * c0, cy + r * s0, z0 + length), (cx + r * c1, cy + r * s1, z0 + length), (cx + (r - th) * c1, cy + (r - th) * s1, z0 + length), (cx + (r - th) * c0, cy + (r - th) * s0, z0 + length)]
        P(m, pts, uv4, (0, 0, 1))
    for t, sg in ((a0, 1), (a1, -1)):
        c, s = np.cos(t), np.sin(t)
        pts = [(cx + r * c, cy + r * s, z0), (cx + (r - th) * c, cy + (r - th) * s, z0), (cx + (r - th) * c, cy + (r - th) * s, z0 + length), (cx + r * c, cy + r * s, z0 + length)]
        P(m, pts, uv4, (sg * s, -sg * c, 0))


def lens_img(col, rng):
    n = 128
    yy, xx = np.mgrid[0:n, 0:n]
    d = np.hypot(yy - 63.5, xx - 63.5) / 63.5
    c = np.array(col, float)
    out = c[None, None, :] * (0.85 - 0.45 * d**2)[..., None]
    steps = (np.floor(d * 9) % 2) * 0.14 + 0.06 * np.sin(d * 40)
    out *= (1 - steps)[..., None]
    core = np.hypot(yy - 63.5, xx - 63.5) < 16
    out[core] = np.minimum(c * 1.05 + 20, 255)
    out[d > 0.9] = (20, 20, 22)
    out[(d > 0.82) & (d <= 0.9)] = c * 0.3
    for (hy, hx, hr, k) in ((34, 40, 14, 0.55), (92, 88, 20, 0.18)):
        dd = np.hypot(yy - hy, xx - hx) / hr
        out += (np.clip(1 - dd, 0, 1) ** 1.5 * 255 * k)[..., None]
    out *= (1 + (pfbm(n, n, rng, 10, 2) - 0.5) * 0.12)[..., None]
    return np.clip(out, 0, 255)


def chip(a, r, rng, under, k=0.58, cell=14):
    x, y, w, h = r
    s = a[y : y + h, x : x + w]
    nz = pfbm(h, w, rng, cell, 3) * 0.7 + rng.random((h, w)) * 0.3
    mask = np.clip((nz - k) * 8, 0, 1)[..., None]
    s[:] = s * (1 - mask) + np.array(under, float) * mask


def paint_atlas():
    rng = np.random.default_rng(41)
    a = tex(1024, 1024, (30, 30, 32))
    x, y, w, h = R["plate"]
    psolid(a, R["plate"], (18, 18, 20), rng, 0.2, 40)
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    wh = edge < 14
    sub = a[y : y + h, x : x + w]
    sub[wh] = np.array((226, 226, 220)) * (1 + (pfbm(h, w, rng, 20, 2) - 0.5) * 0.12)[wh][:, None]
    for cyp in CY:
        py = int((PT - cyp) * 432)
        d = np.hypot(yy - py, xx - 128)
        sub[(d < 62) & (d >= 56)] = (60, 62, 64)
        sub[d < 56] = (8, 8, 10)
    for bx, by in ((26, 30), (230, 30), (26, 834), (230, 834), (26, 432), (230, 432)):
        sub[by - 5 : by + 6, bx - 5 : bx + 6] = (120, 122, 124)
        sub[by - 2 : by + 3, bx - 2 : bx + 3] = (170, 172, 172)
    chip(a, R["plate"], rng, (60, 60, 62), 0.7, 30)
    sub *= (1 - 0.2 * np.linspace(0, 1, h) ** 3)[:, None, None]
    for nm, base in (("mastw", (222, 220, 212)), ("red", (178, 32, 30))):
        psolid(a, R[nm], base, rng, 0.07, 24)
        pstreaks(a, R[nm], rng, 0.18)
        chip(a, R[nm], rng, (112, 108, 100), 0.66, 20)
        chip(a, R[nm], rng, (120, 66, 40), 0.74, 12)
    psolid(a, R["steel"], (126, 130, 132), rng, 0.12, 20)
    a[0:256, 768:1024] *= (0.92 + rng.random((256, 256)) * 0.18)[..., None]
    pstreaks(a, R["steel"], rng, 0.2)
    chip(a, R["steel"], rng, (110, 70, 48), 0.78, 14)
    psolid(a, R["conc"], (150, 146, 136), rng, 0.16, 36)
    chip(a, R["conc"], rng, (120, 116, 108), 0.62, 10)
    pstreaks(a, R["conc"], rng, 0.25)
    psolid(a, R["grate"], (66, 68, 70), rng, 0.1, 10)
    for gx in range(0, 256, 12):
        a[256:384, 512 + gx : 512 + gx + 4] *= 0.45
    for gy in range(0, 128, 12):
        a[256 + gy : 256 + gy + 4, 512:768] *= 0.45
    psolid(a, R["blk"], (22, 22, 24), rng, 0.12, 8)
    px, py, pw, ph = R["tab"]
    a[py : py + ph, px : px + pw] = (236, 236, 230)
    for t in range(8):
        a[py + t : py + t + 1, px : px + pw] = (20, 20, 20)
        a[py + ph - 1 - t : py + ph - t, px : px + pw] = (20, 20, 20)
        a[py : py + ph, px + t : px + t + 1] = (20, 20, 20)
        a[py : py + ph, px + pw - 1 - t : px + pw - t] = (20, 20, 20)
    for gi, ch in enumerate("S1"):
        for r_, row in enumerate(GLYPH[ch]):
            for c_, v in enumerate(row):
                if v == "1":
                    a[py + 22 + r_ * 20 : py + 42 + r_ * 20, px + 30 + gi * 110 + c_ * 18 : px + 48 + gi * 110 + c_ * 18] = (20, 20, 20)
    psolid(a, R["hood"], (14, 14, 16), rng, 0.14, 10)
    dx, dy, dw, dh = R["dwf"]
    psolid(a, R["dwf"], (18, 18, 20), rng, 0.2, 20)
    y2, x2 = np.mgrid[0:dh, 0:dw]
    sub2 = a[dy : dy + dh, dx : dx + dw]
    sub2[np.minimum(np.minimum(x2, dw - 1 - x2), np.minimum(y2, dh - 1 - y2)) < 7] = (226, 226, 220)
    for cyd in (0.123, 0.477):
        d = np.hypot(y2 - int(cyd * 512), x2 - 64)
        sub2[(d < 56) & (d >= 50)] = (60, 62, 64)
        sub2[d < 50] = (8, 8, 10)
    jx, jy, jw, jh = R["jb"]
    psolid(a, R["jb"], (150, 154, 156), rng, 0.1, 22)
    a[jy + 20 : jy + 24, jx : jx + jw] *= 0.5
    a[jy + jh - 24 : jy + jh - 20, jx : jx + jw] *= 0.5
    a[jy + 110 : jy + 150, jx + 190 : jx + 215] = (60, 62, 64)
    a[jy + 40 : jy + 80, jx + 60 : jx + 120] = (210, 40, 36)
    chip(a, R["jb"], rng, (110, 70, 48), 0.76, 12)
    for nm, col in (("green", (24, 150, 70)), ("orange_top", (226, 130, 18)), ("red", (190, 24, 26)), ("white", (226, 228, 222)), ("blue", (36, 80, 210))):
        lx, ly, lw, lh = LP[nm]
        a[ly : ly + lh, lx : lx + lw] = lens_img(col, rng)
    return a


def bolt(m, x, y, z, reg, r=0.008, d=0.007):
    cyl(m, (x, y, z), (x, y, z + d), r, 6, reg, (False, True))


def model_semaphore():
    a = paint_atlas()
    foot, mast, plat, lad, head = Mesh(), Mesh(), Mesh(), Mesh(), Mesh()
    C = {k: R["conc"] for k in ("pz", "nz", "px", "nx", "py")}
    box(foot, -0.2, 0.2, 0.0, 0.26, -0.42, 0.2, C)
    box(foot, -0.17, 0.17, 0.26, 0.31, -0.39, 0.17, C)
    cyl(foot, (0, 0.31, 0), (0, 0.34, 0), 0.15, 20, R["steel"], (False, True))
    for sx, sz in ((-0.1, -0.1), (0.1, -0.1), (-0.1, 0.1), (0.1, 0.1)):
        cyl(foot, (sx, 0.34, sz), (sx, 0.37, sz), 0.014, 6, R["steel"], (False, True))
    cyl(foot, (0, 0.34, 0), (0, 0.5, 0), 0.056, 20, R["steel"], (False, False), 0.092)
    for k in range(12):
        ya, yb = 0.5 + k * 0.48, min(0.5 + (k + 1) * 0.48, 6.08)
        cyl(mast, (0, ya, 0), (0, yb, 0), 0.056, 20, R["red"] if k % 2 == 0 else R["mastw"], (False, False))
        if k:
            cyl(mast, (0, ya - 0.012, 0), (0, ya + 0.012, 0), 0.06, 20, R["steel"], (False, False))
    cyl(mast, (0, 6.08, 0), (0, 6.12, 0), 0.056, 20, R["steel"], (False, True))
    cyl(mast, (0, 4.14, 0), (0, 4.34, 0), 0.075, 20, R["steel"], (True, True))
    rprism(mast, rrect(-0.13, 0.13, 1.0, 1.5, 0.02, 3), 0.056, 0.2, front=R["jb"], side=R["steel"], bounds=(-0.13, 0.13, 1.0, 1.5))
    cyl(mast, (0, 1.5, 0.075), (0, 4.14, 0.075), 0.014, 8, R["blk"], (False, True))
    for yy in (1.9, 2.8, 3.7):
        cyl(mast, (0, yy, 0.0), (0, yy + 0.02, 0.0), 0.066, 14, R["steel"], (True, True))
    for yy in (0.9, 1.9, 2.9, 3.8):
        cyl(mast, (0, yy, -0.056), (0, yy, -0.5), 0.011, 6, R["steel"], (False, True))
        boxall(mast, -0.03, 0.03, yy - 0.025, yy + 0.025, -0.07, -0.05, R["steel"], ("ny",))
    for sx in (-0.2, 0.2):
        box(lad, sx - 0.018, sx + 0.018, 0.3, 4.55, -0.508, -0.492, {k: R["steel"] for k in ("pz", "nz", "px", "nx", "py")})
    for k in range(int((4.45 - 0.5) / 0.3) + 1):
        yy = 0.5 + 0.3 * k
        cyl(lad, (-0.2, yy, -0.5), (0.2, yy, -0.5), 0.014, 8, R["steel"], (False, False))
    for hy in (2.4, 3.0, 3.6, 4.2):
        seg = 14
        for i in range(seg):
            t0 = -0.65 * PI + 1.3 * PI * i / seg
            t1 = -0.65 * PI + 1.3 * PI * (i + 1) / seg
            p0 = (0.38 * np.sin(t0), hy, -0.5 - 0.38 * np.cos(t0))
            p1 = (0.38 * np.sin(t1), hy, -0.5 - 0.38 * np.cos(t1))
            cyl(lad, p0, p1, 0.007, 4, R["steel"], (False, False))
    for sx in (-0.37, 0.37, 0.0):
        zz = -0.5 - (0.38 if sx == 0.0 else 0.0)
        cyl(lad, (sx, 2.4, zz), (sx, 4.2, zz), 0.007, 4, R["steel"], (False, False))
    box(plat, -0.29, 0.29, 3.77, 3.8, -0.62, 0.06, {k: R["grate"] for k in ("pz", "nz", "px", "nx", "py", "ny")})
    for sx in (-0.29, 0.29):
        box(plat, sx - 0.006, sx + 0.006, 3.8, 3.86, -0.62, 0.06, {k: R["steel"] for k in ("px", "nx", "py")})
    for sx, sz in ((-0.28, 0.05), (0.28, 0.05), (-0.28, -0.6), (0.28, -0.6), (-0.28, -0.28), (0.28, -0.28)):
        cyl(plat, (sx, 3.8, sz), (sx, 4.5, sz), 0.016, 8, R["steel"], (False, True))
    for yy in (4.5, 4.15):
        cyl(plat, (-0.28, yy, 0.05), (0.28, yy, 0.05), 0.014, 8, R["steel"], (False, False))
        cyl(plat, (-0.28, yy, 0.05), (-0.28, yy, -0.6), 0.014, 8, R["steel"], (False, False))
        cyl(plat, (0.28, yy, 0.05), (0.28, yy, -0.6), 0.014, 8, R["steel"], (False, False))
    for sx in (-0.2, 0.2):
        cyl(plat, (sx, 3.77, -0.05), (sx * 0.2, 3.1, -0.056), 0.014, 6, R["steel"], (False, False))
    rprism(head, rrect(-PW / 2, PW / 2, PB, PT, 0.045, 5), 0.07, FRONT, front=R["plate"], side=R["blk"], bounds=(-PW / 2, PW / 2, PB, PT))
    for cy in CY:
        rprism(head, rrect(-0.135, 0.135, cy - 0.171, cy + 0.171, 0.05, 4), -0.09, 0.07, back=R["blk"], side=R["blk"], bounds=(-0.135, 0.135, cy - 0.171, cy + 0.171))
    rprism(head, rrect(-0.11, 0.11, 4.22, 4.37, 0.012, 3), FRONT, FRONT + 0.012, front=R["tab"], side=R["tab"], bounds=(-0.11, 0.11, 4.22, 4.37))
    for bx, by in ((-0.275, PT - 0.03), (0.275, PT - 0.03), (-0.275, PB + 0.03), (0.275, PB + 0.03), (-0.275, 5.33), (0.275, 5.33)):
        bolt(head, bx, by, FRONT, R["steel"])
    parts = {"foot": (foot, "atlas"), "mast": (mast, "atlas"), "ladder": (lad, "atlas"), "platform": (plat, "atlas"), "head": (head, "atlas")}
    for i, (nm, col) in enumerate(LENS):
        cy = CY[i]
        collar(head, 0, cy, FRONT, 0.1, 0.12, 0.012, R["steel"])
        hood(head, 0.0, cy, FRONT + 0.012, 0.54, 0.128, R["hood"])
        lm = Mesh()
        dome(lm, 0.0, cy, FRONT - 0.004, 0.1, 24, LP[nm], 0.022)
        parts["lamp_" + nm] = (lm, "atlas")
    return parts, {"atlas": a}


def model_dwarf():
    a = paint_atlas()
    body, lw, lb = Mesh(), Mesh(), Mesh()
    C = {k: R["conc"] for k in ("pz", "nz", "px", "nx", "py")}
    box(body, -0.22, 0.22, 0.0, 0.18, -0.3, 0.2, C)
    box(body, -0.17, 0.17, 0.18, 0.214, -0.25, 0.15, C)
    for sx, sz in ((-0.12, -0.2), (0.12, -0.2), (-0.12, 0.1), (0.12, 0.1)):
        cyl(body, (sx, 0.214, sz), (sx, 0.24, sz), 0.012, 6, R["steel"], (False, True))
    b = (-0.125, 0.125, 0.214, 1.122)
    rprism(body, rrect(b[0], b[1], b[2], b[3], 0.04, 5), -0.17, 0.0, front=R["dwf"], back=R["blk"], side=R["blk"], bounds=b)
    rprism(body, rrect(-0.11, 0.11, 1.128, 1.277, 0.012, 3), -0.079, -0.066, front=R["tab"], back=R["tab"], side=R["tab"], bounds=(-0.11, 0.11, 1.128, 1.277))
    for cy, nm, mesh in ((0.999, "blue", lb), (0.645, "white", lw)):
        collar(body, 0.0, cy, 0.0, 0.1, 0.12, 0.012, R["steel"])
        hood(body, 0.0, cy, 0.012, 0.3, 0.128, R["hood"])
        dome(mesh, 0.0, cy, -0.004, 0.1, 24, LP[nm], 0.022)
    return {"body": (body, "atlas"), "lamp_blue": (lb, "atlas"), "lamp_white": (lw, "atlas")}, {"atlas": a}


MODELS = {"c_semaphore": model_semaphore, "c_semaphore_dwarf": model_dwarf}


def main():
    for name, fn in MODELS.items():
        parts, images = fn()
        B.export_model(name, parts, images)


if __name__ == "__main__":
    main()
