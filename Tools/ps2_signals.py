import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Vector  # noqa: E402

import ps2_buildings as B  # noqa: E402
from ps2_buildings import psolid, pstreaks, pfbm, make_material, make_object, vr  # noqa: E402
from ps2_industry import PI, Mesh, P, Q, box, cyl, tex, write_png, finish, render  # noqa: E402
from ps2_rail import rrect, rprism, collar, dome, hood  # noqa: E402

ROOT = B.ROOT
OUT = os.path.join(ROOT, "Source", "assets", "pack", "ps2_rail", "model")
BLEND, PREVIEW = B.BLEND, B.PREVIEW
S = 512
RG = dict(
    blk=(0, 0, 128, 128), steel=(128, 0, 128, 128), wht=(256, 0, 64, 64), hood=(320, 0, 192, 64), conc=(0, 128, 128, 128), grate=(128, 128, 128, 64),
    jb=(256, 128, 128, 128), tab=(128, 192, 128, 64), green=(384, 128, 64, 64), orange=(448, 128, 64, 64), red=(384, 192, 64, 64), white=(448, 192, 64, 64),
    blue=(0, 256, 64, 64), dark=(64, 256, 64, 64),
)
LENSCOL = dict(green=(24, 150, 70), orange=(226, 130, 18), red=(190, 24, 26), white=(226, 228, 222), blue=(36, 80, 210), dark=(12, 14, 16))
CH, LR = 0.35, 0.1


def lens_img(col, rng, n=64):
    yy, xx = np.mgrid[0:n, 0:n]
    d = np.hypot(yy - (n - 1) / 2, xx - (n - 1) / 2) / ((n - 1) / 2)
    c = np.array(col, float)
    out = c[None, None, :] * (0.85 - 0.45 * d**2)[..., None]
    out *= (1 - ((np.floor(d * 8) % 2) * 0.14 + 0.05 * np.sin(d * 36)))[..., None]
    out[np.hypot(yy - n / 2, xx - n / 2) < n / 8] = np.minimum(c * 1.05 + 20, 255)
    out[d > 0.9] = (20, 20, 22)
    out[(d > 0.82) & (d <= 0.9)] = c * 0.3
    for (hy, hx, hr, k) in ((n * 0.27, n * 0.31, n * 0.11, 0.5), (n * 0.72, n * 0.69, n * 0.16, 0.15)):
        out += (np.clip(1 - np.hypot(yy - hy, xx - hx) / hr, 0, 1) ** 1.5 * 255 * k)[..., None]
    return np.clip(out, 0, 255)


def chip(a, r, rng, under, k=0.6, cell=10):
    x, y, w, h = r
    s = a[y : y + h, x : x + w]
    nz = pfbm(h, w, rng, cell, 3) * 0.7 + rng.random((h, w)) * 0.3
    m = np.clip((nz - k) * 8, 0, 1)[..., None]
    s[:] = s * (1 - m) + np.array(under, float) * m


def atlas():
    rng = np.random.default_rng(51)
    a = tex(S, S, (30, 30, 32))
    psolid(a, RG["blk"], (20, 20, 22), rng, 0.2, 16)
    chip(a, RG["blk"], rng, (64, 64, 66), 0.72, 12)
    psolid(a, RG["steel"], (128, 132, 134), rng, 0.12, 14)
    a[0:128, 128:256] *= (0.92 + rng.random((128, 128)) * 0.18)[..., None]
    pstreaks(a, RG["steel"], rng, 0.2)
    chip(a, RG["steel"], rng, (110, 70, 48), 0.78, 10)
    psolid(a, RG["wht"], (228, 228, 222), rng, 0.05, 8)
    psolid(a, RG["hood"], (14, 14, 16), rng, 0.14, 10)
    a[0:64, 320:512] *= (0.8 + 0.4 * np.linspace(0, 1, 64) ** 0.5)[:, None, None]
    psolid(a, RG["conc"], (150, 146, 136), rng, 0.16, 24)
    chip(a, RG["conc"], rng, (120, 116, 108), 0.62, 8)
    pstreaks(a, RG["conc"], rng, 0.25)
    psolid(a, RG["grate"], (66, 68, 70), rng, 0.1, 8)
    for g in range(0, 128, 8):
        a[128:192, 128 + g : 128 + g + 3] *= 0.45
    for g in range(0, 64, 8):
        a[128 + g : 128 + g + 3, 128:256] *= 0.45
    jx, jy, jw, jh = RG["jb"]
    psolid(a, RG["jb"], (150, 154, 156), rng, 0.1, 18)
    a[jy + 12 : jy + 14, jx : jx + jw] *= 0.5
    a[jy + jh - 14 : jy + jh - 12, jx : jx + jw] *= 0.5
    a[jy + 50 : jy + 72, jx + 98 : jx + 112] = (60, 62, 64)
    a[jy + 20 : jy + 40, jx + 30 : jx + 60] = (210, 40, 36)
    chip(a, RG["jb"], rng, (110, 70, 48), 0.76, 10)
    tx, ty, tw, th = RG["tab"]
    a[ty : ty + th, tx : tx + tw] = (236, 236, 230)
    for t in range(4):
        a[ty + t, tx : tx + tw] = (20, 20, 20)
        a[ty + th - 1 - t, tx : tx + tw] = (20, 20, 20)
        a[ty : ty + th, tx + t] = (20, 20, 20)
        a[ty : ty + th, tx + tw - 1 - t] = (20, 20, 20)
    for nm, col in LENSCOL.items():
        lx, ly, lw, lh = RG[nm]
        a[ly : ly + lh, lx : lx + lw] = lens_img(col, rng)
    return a


def capsule(w, h, seg=10):
    r = w / 2
    yc = h / 2 - r
    pts = [(r, -yc), (r, yc)]
    for k in range(1, seg):
        t = PI * k / seg
        pts.append((r * np.cos(t), yc + r * np.sin(t)))
    pts += [(-r, yc), (-r, -yc)]
    for k in range(1, seg):
        t = PI + PI * k / seg
        pts.append((r * np.cos(t), -yc + r * np.sin(t)))
    return pts


def slots_y(n, dwarf=False):
    H = CH * n + (0.21 if dwarf else 0.28)
    c = [(n - 1) / 2 * CH - k * CH for k in range(n)]
    return H, c


def head(n, dwarf=False):
    m = Mesh()
    H, cs = slots_y(n, dwarf)
    W = 0.25 if dwarf else 0.595
    hl = 0.3 if dwarf else 0.55
    bw = 0.02 if dwarf else 0.03
    rprism(m, capsule(W, H), 0.066, 0.072, front=None, back=RG["wht"], side=RG["wht"], bounds=(-W / 2, W / 2, -H / 2, H / 2))
    rprism(m, capsule(W - 2 * bw, H - 2 * bw), 0.07, 0.092, front=RG["blk"], side=RG["blk"], bounds=(-W / 2, W / 2, -H / 2, H / 2))
    cw = 0.2 if dwarf else 0.26
    for y in cs:
        rprism(m, rrect(-cw / 2, cw / 2, y - 0.171, y + 0.171, 0.05, 4), -0.09, 0.07, back=RG["blk"], side=RG["blk"], bounds=(-cw / 2, cw / 2, y - 0.171, y + 0.171))
        collar(m, 0, y, 0.092, 0.1, 0.12 if not dwarf else 0.118, 0.012, RG["steel"])
        hood(m, 0, y, 0.104, hl, 0.128 if not dwarf else 0.124, RG["hood"])
        for k in range(24):
            pass
        fill_dark(m, 0, y)
    for sy in (H / 2 - 0.22, -H / 2 + 0.22):
        rprism(m, rrect(-0.1, 0.1, sy - 0.05, sy + 0.05, 0.01, 3), -0.13, -0.09, front=RG["steel"], side=RG["steel"], bounds=(-0.1, 0.1, sy - 0.05, sy + 0.05))
        for bx in (-0.07, 0.07):
            cyl(m, (bx, sy, -0.13), (bx, sy, -0.145), 0.012, 6, RG["steel"], (False, True))
    rprism(m, rrect(-0.1, 0.1, -H / 2 - 0.13, -H / 2 + 0.02, 0.015, 3), -0.08, 0.06, front=RG["jb"], side=RG["steel"], bounds=(-0.1, 0.1, -H / 2 - 0.13, -H / 2 + 0.02))
    cyl(m, (0.06, -H / 2 - 0.13, -0.01), (0.06, -H / 2 - 0.2, -0.01), 0.012, 8, RG["blk"], (False, True))
    empties = [("slot_%d" % (k + 1), (0, y, 0.0)) for k, y in enumerate(cs)] + [("mount_back", (0, 0, -0.145))]
    return m, empties


def fill_dark(m, x, y):
    dome(m, x, y, 0.072, 0.1, 16, RG["dark"], 0.004)


def tube(m, x, z, y0, y1, r, reg, n=20, v=None):
    cyl(m, (x, y0, z), (x, y1, z), r, n, reg, (False, False))


def lens_set():
    parts = {}
    for nm in ("green", "orange", "red", "white", "blue", "dark"):
        lm = Mesh()
        dome(lm, 0, 0, 0.0, LR, 24, RG[nm], 0.022)
        parts["lens_" + nm] = lm
    return parts


def mast_shaft_tex(kind, rng):
    w, h = 256, 512
    a = tex(w, h, (200, 200, 200))
    bands = {"m1": [(178, 32, 30), (222, 220, 212)], "m2": [(222, 220, 212), (222, 220, 212)], "m3": [(128, 132, 136), (128, 132, 136)], "m4": [(24, 24, 26), (226, 226, 220)]}[kind]
    for k, col in enumerate(bands):
        r = (0, k * 256, 256, 256)
        psolid(a, r, col, rng, 0.07, 24)
        pstreaks(a, r, rng, 0.2)
        chip(a, r, rng, (112, 108, 100), 0.66, 16)
        chip(a, r, rng, (120, 66, 40), 0.74, 10)
    a[0:3, :] *= 0.55
    a[253:259, :] *= 0.6
    a[509:512, :] *= 0.55
    return a


def steel_shaft_tex(rng, w=128, h=128):
    a = tex(w, h, (128, 132, 134))
    psolid(a, (0, 0, w, h), (128, 132, 134), rng, 0.12, 14)
    pstreaks(a, (0, 0, w, h), rng, 0.2)
    return a


def model_mast():
    rng = np.random.default_rng(52)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    cyl(base, (0, 0.0, 0), (0, 0.04, 0), 0.17, 24, RG["steel"], (False, True))
    for sx, sz in ((-0.12, -0.12), (0.12, -0.12), (-0.12, 0.12), (0.12, 0.12)):
        cyl(base, (sx, 0.04, sz), (sx, 0.09, sz), 0.016, 6, RG["steel"], (False, True))
        cyl(base, (sx, 0.04, sz), (sx, 0.055, sz), 0.026, 6, RG["steel"], (False, True))
    cyl(base, (0, 0.04, 0), (0, 0.2, 0), 0.095, 24, RG["steel"], (False, False), 0.12)
    rprism(base, rrect(-0.15, 0.15, 0.8, 1.45, 0.02, 3), 0.1, 0.24, front=RG["jb"], side=RG["steel"], bounds=(-0.15, 0.15, 0.8, 1.45))
    cyl(base, (0, 1.45, 0.14), (0, 2.6, 0.14), 0.016, 8, RG["blk"], (False, True))
    cyl(base, (0.0, 0.2, 0.0), (0.0, 0.2, 0.0), 0.0001, 3, RG["steel"], (False, False)) if False else None
    y0, y1, tile, R_ = 0.2, 5.6, 1.0, 0.095
    from ps2_industry import ring
    ring(shaft, 0, 0, R_, R_, y0, y1, 24, (0, 0, 256, 512), 0, 1, False, True, 0.0, vr(y1, y0, tile))
    cyl(top, (0, 5.6, 0), (0, 5.64, 0), 0.105, 24, RG["steel"], (False, True))
    for k in range(10):
        a0, a1 = 2 * PI * k / 10, 2 * PI * (k + 1) / 10
        t = 0.095
        P(top, [(t * np.sin(a0), 5.64, t * np.cos(a0)), (t * np.sin(a1), 5.64, t * np.cos(a1)), (0, 5.78, 0)], [(130, 10), (160, 10), (145, 40)], (np.sin((a0 + a1) / 2), 0.7, np.cos((a0 + a1) / 2)))
    cyl(top, (0, 5.78, 0), (0, 5.82, 0), 0.012, 6, RG["steel"], (False, True))
    empties = [("mount_top", (0, 5.6, 0)), ("mount_side_l", (-0.095, 5.2, 0)), ("mount_side_r", (0.095, 5.2, 0)), ("mount_ladder", (0, 0.0, -0.095)), ("base_top", (0, 0.2, 0))]
    imgs = {"atlas": atlas(), "shaft": mast_shaft_tex("m1", rng)}
    variants = {k: mast_shaft_tex(k, np.random.default_rng(60 + i)) for i, k in enumerate(("m1", "m2", "m3", "m4"))}
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, imgs, empties, variants


def model_ladder():
    rng = np.random.default_rng(53)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    box(base, -0.24, 0.24, 0.0, 0.05, -0.06, 0.06, {k: RG["steel"] for k in ("pz", "nz", "px", "nx", "py", "ny")})
    for sx in (-0.2, 0.2):
        box(shaft, sx - 0.018, sx + 0.018, 0.05, 4.4, -0.006, 0.006, {k: (0, 0, 128, 128) for k in ("pz", "nz", "px", "nx")})
    for k in range(14):
        yy = 0.25 + 0.3 * k
        if yy < 4.35:
            cyl(shaft, (-0.2, yy, 0), (0.2, yy, 0), 0.014, 8, (0, 0, 128, 128), (False, False))
    for hy in (2.2, 2.9, 3.6, 4.3):
        for i in range(14):
            t0, t1 = -0.65 * PI + 1.3 * PI * i / 14, -0.65 * PI + 1.3 * PI * (i + 1) / 14
            cyl(shaft, (0.4 * np.sin(t0), hy, -0.4 * np.cos(t0) + 0.4), (0.4 * np.sin(t1), hy, -0.4 * np.cos(t1) + 0.4), 0.007, 4, (0, 0, 128, 128), (False, False))
    for sx, zz in ((-0.4, 0.4), (0.4, 0.4), (0.0, 0.0)):
        cyl(shaft, (sx, 2.2, zz), (sx, 4.3, zz), 0.007, 4, (0, 0, 128, 128), (False, False))
    box(top, -0.24, 0.24, 4.4, 4.44, -0.06, 0.06, {k: RG["steel"] for k in ("pz", "nz", "px", "nx", "py", "ny")})
    imgs = {"atlas": atlas(), "shaft": steel_shaft_tex(rng)}
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, imgs, [("attach_mast", (0, 0.0, 0.0))], None


def model_arm():
    m = Mesh()
    cyl(m, (0, -0.1, 0), (0, 0.1, 0), 0.13, 20, RG["steel"], (True, True))
    cyl(m, (0, 0, 0), (1.5, 0, 0), 0.04, 10, RG["steel"], (False, True))
    cyl(m, (0.15, -0.1, 0), (1.0, -0.55, 0), 0.025, 8, RG["steel"], (False, False))
    cyl(m, (1.0, -0.55, 0), (1.0, 0, 0), 0.02, 6, RG["steel"], (False, False))
    for bx in (-0.12, 0.12):
        cyl(m, (bx, 0.0, 0.13), (bx, 0.0, 0.16), 0.016, 6, RG["steel"], (False, True))
    rprism(m, rrect(-0.12, 0.12, -0.12, 0.12, 0.015, 3), 1.5, 1.53, front=RG["steel"], side=RG["steel"], bounds=(-0.12, 0.12, -0.12, 0.12))
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("arm_end", (1.5, 0, 0.03))], None


def model_band():
    m = Mesh()
    rprism(m, rrect(-0.21, 0.21, -0.05, 0.05, 0.04, 5), -0.06, 0.04, front=RG["blk"], back=RG["blk"], side=RG["blk"], bounds=(-0.21, 0.21, -0.05, 0.05))
    rprism(m, rrect(-0.17, 0.17, -0.03, 0.03, 0.025, 4), 0.04, 0.048, front=RG["orange"], side=RG["blk"], bounds=(-0.17, 0.17, -0.03, 0.03))
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("band_top", (0, 0.05, 0.0)), ("mount_back", (0, 0, -0.06))], None


def model_plate():
    m = Mesh()
    rprism(m, rrect(-0.11, 0.11, -0.075, 0.075, 0.012, 3), 0.0, 0.012, front=RG["tab"], back=RG["steel"], side=RG["steel"], bounds=(-0.11, 0.11, -0.075, 0.075))
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("mount_back", (0, 0, 0))], None


def model_found_conc():
    m = Mesh()
    C = {k: RG["conc"] for k in ("pz", "nz", "px", "nx", "py")}
    box(m, -0.22, 0.22, 0.0, 0.26, -0.44, 0.22, C)
    box(m, -0.19, 0.19, 0.26, 0.31, -0.41, 0.19, C)
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("mast_base", (0, 0.31, 0))], None


def model_found_steel():
    m = Mesh()
    cyl(m, (0, 0.0, 0), (0, 0.5, 0), 0.14, 20, RG["steel"], (False, False))
    cyl(m, (0, 0.5, 0), (0, 0.53, 0), 0.2, 20, RG["steel"], (True, True))
    for k in range(4):
        a = PI / 2 * k
        box(m, -0.012 + 0.2 * np.sin(a) * 0.0, 0.012, 0.0, 0.0, 0, 0, {}) if False else None
        cyl(m, (0.16 * np.sin(a), 0.0, 0.16 * np.cos(a)), (0.14 * np.sin(a), 0.42, 0.14 * np.cos(a)), 0.02, 4, RG["steel"], (False, False))
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("mast_base", (0, 0.53, 0))], None


def model_foot_low():
    m = Mesh()
    C = {k: RG["conc"] for k in ("pz", "nz", "px", "nx", "py")}
    box(m, -0.22, 0.22, 0.0, 0.18, -0.3, 0.2, C)
    box(m, -0.17, 0.17, 0.18, 0.214, -0.25, 0.15, C)
    for sx, sz in ((-0.12, -0.2), (0.12, -0.2), (-0.12, 0.1), (0.12, 0.1)):
        cyl(m, (sx, 0.214, sz), (sx, 0.24, sz), 0.012, 6, RG["steel"], (False, True))
    return {"main": (m, "atlas")}, {"atlas": atlas()}, [("head_base", (0, 0.214, 0))], None


def export_kit(name, parts, images, empties, variants=None, uvsize=S, preview_dims=None):
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    os.makedirs(B.BLEND, exist_ok=True)
    os.makedirs(B.PREVIEW, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats, sizes = {}, {}
    for key, arr in images.items():
        png = os.path.join(folder, name + ("" if key == "atlas" else "_" + key) + ".png")
        write_png(png, finish(arr))
        mats[key] = make_material(name + "_" + key, png)
        sizes[key] = (arr.shape[1], arr.shape[0])
    objs = []
    for pn, (mesh, key) in parts.items():
        W, H = sizes[key]
        objs.append(make_object(pn, mesh, W, H, mats[key]))
    for en, loc in empties:
        e = bpy.data.objects.new(en, None)
        e.empty_display_type = "ARROWS"
        e.empty_display_size = 0.05
        e.location = (loc[0], -loc[2], loc[1])
        bpy.context.scene.collection.objects.link(e)
        objs.append(e)
    meshes = [o for o in objs if o.type == "MESH"]
    pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    xs, ys, zs = [v.x for v in pts], [v.z for v in pts], [-v.y for v in pts]
    dims = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
    tris = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in meshes)
    print("REPORT %s tris=%d size=%.2f x %.2f x %.2f" % (name, tris, dims[0], dims[1], dims[2]))
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    glb = os.path.join(folder, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", use_selection=True, export_apply=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(B.BLEND, name + ".blend"), compress=True)
    shutil.copy(glb, os.path.join(B.PREVIEW, name + ".glb"))
    if variants:
        for k, arr in variants.items():
            write_png(os.path.join(folder, name + "_shaft_%s.png" % k), finish(arr))
    return dims, tris


def apply_uv_fix():
    pass


def tr_mesh(mesh, dx, dy, dz):
    m = Mesh()
    for pts, uv, vn in mesh.faces:
        m.faces.append(([(p[0] + dx, p[1] + dy, p[2] + dz) for p in pts], list(uv), vn))
    return m


MODELS = {}
for n in range(1, 7):
    MODELS["c_sig_head_%d" % n] = (lambda n=n: head_model(n, False))
for n in range(2, 7):
    MODELS["c_sig_dhead_%d" % n] = (lambda n=n: head_model(n, True))


def head_model(n, dwarf):
    m, emp = head(n, dwarf)
    return {"head": (m, "atlas")}, {"atlas": atlas()}, emp, None


def lens_model():
    parts = {k: (v, "atlas") for k, v in lens_set().items()}
    return parts, {"atlas": atlas()}, [], None


MODELS["c_sig_lens"] = lens_model
MODELS["c_sig_mast"] = model_mast
MODELS["c_sig_ladder"] = model_ladder
MODELS["c_sig_arm"] = model_arm
MODELS["c_sig_band"] = model_band
MODELS["c_sig_plate"] = model_plate
MODELS["c_sig_found_conc"] = model_found_conc
MODELS["c_sig_found_steel"] = model_found_steel
MODELS["c_sig_foot_low"] = model_foot_low


def main():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    names = argv or list(MODELS)
    for name in names:
        parts, images, empties, variants = MODELS[name]()
        export_kit(name, parts, images, empties, variants)


if __name__ == "__main__":
    main()
