import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Vector  # noqa: E402

from ps2_industry import (  # noqa: E402
    PI, Mesh, P, Q, V, box, boxall, ring, ring_flat, fan, cone, cyl, tex, rect, solid, streaks, steel, conc,
    brick, corrug, window, ladder_tex, grime_bottom, ao, newell, nrm, to_blender, finish, write_png, render,
)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACK = os.path.join(ROOT, "Source", "assets", "pack", "ps2_buildings")
MODEL_DIR = os.path.join(PACK, "model")
TILING_DIR = os.path.join(PACK, "tiling_texture")
TEXSRC = os.path.join(ROOT, "mds", "Models", "tex_src")
BLEND = os.path.join(ROOT, "mds", "Models", "blend")
PREVIEW = os.path.join(ROOT, "mds", "Models", "preview")

CLASSES = ["tenement", "block", "house", "office", "shop", "school", "church", "industrial", "warehouse", "garage", "barn"]
ROOFS = ["tiles_red", "tiles_brown", "slate", "metal_grey", "metal_rust", "flat_tar", "flat_gravel", "copper"]


def pnoise(h, w, cell, rng):
    gh, gw = max(1, int(round(h / cell))), max(1, int(round(w / cell)))
    g = rng.random((gh, gw))
    ys, xs = np.arange(h) * gh / h, np.arange(w) * gw / w
    y0, x0 = ys.astype(int), xs.astype(int)
    fy, fx = ys - y0, xs - x0
    fy = (fy * fy * (3 - 2 * fy))[:, None]
    fx = (fx * fx * (3 - 2 * fx))[None, :]
    y1, x1 = (y0 + 1) % gh, (x0 + 1) % gw
    a, b, c, d = g[y0][:, x0], g[y0][:, x1], g[y1][:, x0], g[y1][:, x1]
    return a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy


def pfbm(h, w, rng, cell=24, octs=3):
    out, amp, tot = np.zeros((h, w)), 1.0, 0.0
    for _ in range(octs):
        out += amp * pnoise(h, w, max(2, cell), rng)
        tot += amp
        amp *= 0.5
        cell //= 2
    return out / tot


def psolid(a, r, col, rng, k=0.1, cell=20):
    s = V(a, r)
    h, w = s.shape[:2]
    s[:] = np.array(col, float) * (1 + (pfbm(h, w, rng, cell) - 0.5) * 2 * k)[..., None]


def pbrick(a, r, base, mortar, rng, bw=16, bh=6, tone=0.12, dirt=0.18):
    x, y, w, h = r
    yy, xx = np.mgrid[0:h, 0:w]
    row = yy // bh
    xs = xx + (row % 2) * (bw // 2)
    col = (xs // bw) % (w // bw)
    t = (((row * 73856093) ^ (col * 19349663)) % 251) / 251.0 - 0.5
    lx, ly = xs % bw, yy % bh
    out = np.array(base, float)[None, None, :] * (1 + t * tone * 2)[..., None]
    out = out * (1 + 0.14 * (ly == 1) - 0.22 * (ly == bh - 1) - 0.08 * (lx == bw - 1))[..., None]
    out[(ly == 0) | (lx == 0)] = np.array(mortar, float)
    out *= (1 + (pfbm(h, w, rng, 18) - 0.5) * 2 * dirt)[..., None]
    a[y : y + h, x : x + w] = out


def pcorrug(a, r, col, rng, period=8, vertical=True, depth=0.2, k=0.08):
    x, y, w, h = r
    idx = np.arange(w if vertical else h)
    sh = 1 + depth * np.sin(idx * 2 * PI / period)
    s = np.array(col, float)[None, None, :] * (sh[None, :, None] if vertical else sh[:, None, None])
    a[y : y + h, x : x + w] = s * (1 + (pfbm(h, w, rng, 22) - 0.5) * 2 * k)[..., None]


def pstreaks(a, r, rng, k=0.25):
    s = V(a, r)
    h, w = s.shape[:2]
    c = rng.random(w)
    c = (c + np.roll(c, 1) + np.roll(c, -1)) / 3
    s *= (1 - k * (c > 0.52) * (0.4 + 0.6 * c))[None, :, None]


def hoop_rows(a, r, n):
    x, y, w, h = r
    for yy in list(range(y, y + n)) + list(range(y + h - n, y + h)):
        a[yy, x : x + w] = np.array((44, 46, 50)) * (0.9 + 0.2 * np.linspace(0, 1, w)[:, None])


def img_for(kind):
    return kind


def make_material(name, png):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    node = nt.nodes.new("ShaderNodeTexImage")
    img = bpy.data.images.load(png)
    img.name = os.path.basename(png)
    node.image = img
    node.interpolation = "Linear"
    nt.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.9
    for k in ("Specular IOR Level", "Specular"):
        if k in bsdf.inputs:
            bsdf.inputs[k].default_value = 0.1
    img.pack()
    return mat


def make_object(partname, mesh, W, H, mat):
    verts, faces, uvs, normals = [], [], [], []
    for pts, uv, vn in mesh.faces:
        base = len(verts)
        verts += [to_blender(p) for p in pts]
        faces.append(tuple(range(base, base + len(pts))))
        uvs += [(u / W, 1 - v / H) for u, v in uv]
        fn = newell(pts)
        for i in range(len(pts)):
            normals.append(to_blender(nrm(vn[i]) if vn is not None else fn))
    me = bpy.data.meshes.new(partname)
    me.from_pydata(verts, [], faces)
    me.update()
    layer = me.uv_layers.new(name="UVMap")
    for i, uv in enumerate(uvs):
        layer.data[i].uv = uv
    for pl in me.polygons:
        pl.use_smooth = True
    me.normals_split_custom_set(normals)
    me.materials.append(mat)
    obj = bpy.data.objects.new(partname, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def export_model(name, parts, images):
    folder = os.path.join(MODEL_DIR, name)
    os.makedirs(folder, exist_ok=True)
    os.makedirs(BLEND, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats, sizes = {}, {}
    for key, arr in images.items():
        png = os.path.join(folder, name + ("" if key == "atlas" else "_" + key) + ".png")
        write_png(png, finish(arr))
        mats[key] = make_material(name + "_" + key, png)
        sizes[key] = (arr.shape[1], arr.shape[0])
    objs, tris = [], 0
    for partname, (mesh, key) in parts.items():
        W, H = sizes[key]
        objs.append(make_object(partname, mesh, W, H, mats[key]))
        tris += sum(len(p.vertices) - 2 for p in objs[-1].data.polygons)
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    xs, ys, zs = [v.x for v in pts], [v.z for v in pts], [-v.y for v in pts]
    dims = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
    print("REPORT %s tris=%d size=%.2f x %.2f x %.2f y_min=%.2f" % (name, tris, dims[0], dims[1], dims[2], min(ys)))
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    glb = os.path.join(folder, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", use_selection=True, export_apply=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(BLEND, name + ".blend"), compress=True)
    import shutil

    shutil.copy(glb, os.path.join(PREVIEW, name + ".glb"))
    render(None, dims, os.path.join(PREVIEW, name))
    return dims, tris


def vr(y, y0, tile):
    return (y - y0) / tile


def model_chimney():
    rng = np.random.default_rng(11)
    a = tex(256, 256, (120, 110, 100))
    R = dict(red=(0, 0, 128, 52), white=(0, 52, 128, 52), plinth=(128, 0, 128, 96), conc=(128, 96, 128, 64), corbel=(128, 160, 128, 32), soot=(128, 192, 64, 64), band=(192, 192, 64, 32), ladder=(192, 224, 64, 32), door=(0, 104, 64, 56), step=(64, 104, 64, 56))
    brick(a, R["red"], (168, 52, 42), (150, 120, 108), rng, 10, 4, 0.08)
    brick(a, R["white"], (206, 200, 186), (170, 162, 148), rng, 10, 4, 0.05, 0.22)
    for k in ("red", "white"):
        streaks(a, R[k], rng, 0.3)
    brick(a, R["plinth"], (116, 96, 84), (150, 142, 130), rng, 18, 8, 0.15, 0.25)
    grime_bottom(a, R["plinth"], 0.45)
    conc(a, R["conc"], rng)
    brick(a, R["corbel"], (118, 64, 48), (150, 140, 126), rng, 8, 4)
    solid(a, R["soot"], (28, 25, 24), rng, 0.3, 8)
    steel(a, R["band"], rng, (52, 56, 60))
    ladder_tex(a, R["ladder"], 10)
    solid(a, R["door"], (30, 28, 26), rng, 0.2, 6)
    a[104:108, 0:64] = (150, 142, 130)
    a[104:160, 0:5] = (150, 142, 130)
    a[104:160, 59:64] = (150, 142, 130)
    conc(a, R["step"], rng, (120, 118, 110))
    sh = tex(256, 128, (120, 100, 90))
    PAN, LAD = (0, 0, 192, 128), (192, 0, 64, 128)
    pbrick(sh, PAN, (138, 74, 54), (158, 148, 130), rng, 8, 4, 0.12, 0.22)
    pstreaks(sh, PAN, rng, 0.3)
    hoop_rows(sh, PAN, 3)
    ladder_tex(sh, LAD, 20)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    boxall(base, -1.5, 1.5, 0, 0.4, -1.5, 1.5, R["step"], ("ny",))
    h = 1.2
    box(base, -h, h, 0.4, 3.0, -h, h, {"pz": R["plinth"], "nz": R["plinth"], "px": R["plinth"], "nx": R["plinth"], "py": R["conc"]})
    box(base, -0.45, 0.45, 0.4, 1.95, h, h + 0.06, {"pz": R["door"], "px": R["door"], "nx": R["door"], "py": R["door"]})
    rf = lambda y: 1.1 + (0.65 - 1.1) * (y - 3) / 26
    y0, y1, tile = 3.0, 19.6, 6.0
    ring(shaft, 0, 0, rf(y0), rf(y1), y0, y1, 16, PAN, v0=0.0, v1=vr(y1, y0, tile))
    for y in (9.0, 15.0):
        r = rf(y) + 0.05
        ring(shaft, 0, 0, r, r, y - 0.1, y + 0.1, 16, PAN, v0=vr(y - 0.1, y0, tile), v1=vr(y + 0.1, y0, tile))
    yb, yt = 3.4, y1
    zb, zt = rf(yb) * 0.98 + 0.16, rf(yt) * 0.98 + 0.16
    sb, st = rf(yb) * 0.98 - 0.05, rf(yt) * 0.98 - 0.05
    vb, vt = vr(yb, y0, tile), vr(yt, y0, tile)
    Q(shaft, [(-0.25, yb, zb), (0.25, yb, zb), (0.25, yt, zt), (-0.25, yt, zt)], LAD, (0, 0, 1), 0, 1, vb, vt)
    Q(shaft, [(0.25, yb, zb), (0.25, yb, sb), (0.25, yt, st), (0.25, yt, zt)], LAD, (1, 0, 0), 0, 0.2, vb, vt)
    Q(shaft, [(-0.25, yb, sb), (-0.25, yb, zb), (-0.25, yt, zt), (-0.25, yt, st)], LAD, (-1, 0, 0), 0, 0.2, vb, vt)
    ys = [19.6, 21.95, 24.3, 26.65, 29.0]
    regs = [R["white"], R["red"], R["white"], R["red"]]
    for i in range(4):
        ring(top, 0, 0, rf(ys[i]), rf(ys[i + 1]), ys[i], ys[i + 1], 16, regs[i])
    c = R["corbel"]
    ring_flat(top, 0, 0, 0.65, 0.78, 29.0, 16, c, False)
    ring(top, 0, 0, 0.78, 0.78, 29.0, 29.3, 16, c)
    ring_flat(top, 0, 0, 0.78, 0.9, 29.3, 16, c, False)
    ring(top, 0, 0, 0.9, 0.9, 29.3, 29.6, 16, c)
    ring_flat(top, 0, 0, 0.9, 0.98, 29.6, 16, c, False)
    ring(top, 0, 0, 0.98, 0.98, 29.6, 30.0, 16, c)
    ring_flat(top, 0, 0, 0.62, 0.98, 30.0, 16, c, True)
    ring(top, 0, 0, 0.62, 0.62, 29.4, 30.0, 16, R["soot"], inward=True)
    fan(top, 0, 0, 0.62, 29.4, 29.4, 16, R["soot"])
    yb, yt = 19.6, 26.5
    zb, zt = rf(yb) * 0.98 + 0.16, rf(yt) * 0.98 + 0.16
    sb, st = rf(yb) * 0.98 - 0.05, rf(yt) * 0.98 - 0.05
    Q(top, [(-0.25, yb, zb), (0.25, yb, zb), (0.25, yt, zt), (-0.25, yt, zt)], R["ladder"], (0, 0, 1))
    Q(top, [(0.25, yb, zb), (0.25, yb, sb), (0.25, yt, st), (0.25, yt, zt)], R["band"], (1, 0, 0))
    Q(top, [(-0.25, yb, sb), (-0.25, yb, zb), (-0.25, yt, zt), (-0.25, yt, st)], R["band"], (-1, 0, 0))
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 6.0


def model_silo():
    rng = np.random.default_rng(12)
    a = tex(256, 256, (150, 146, 136))
    R = dict(found=(0, 0, 128, 48), roof=(128, 0, 128, 64), pipe=(128, 64, 128, 32), house=(0, 48, 128, 96), plat=(128, 96, 64, 32), band=(192, 96, 64, 32))
    conc(a, R["found"], rng, (120, 116, 108))
    grime_bottom(a, R["found"], 0.4)
    solid(a, R["roof"], (118, 74, 58), rng, 0.2, 14)
    for sx in range(0, 128, 16):
        a[0:64, 128 + sx] *= 0.6
    streaks(a, R["roof"], rng, 0.3)
    solid(a, R["pipe"], (92, 98, 102), rng, 0.08, 12)
    shd = 1 - 0.45 * np.abs(np.linspace(-1, 1, 32)) ** 2
    a[64:96, 128:256] *= shd[:, None, None]
    solid(a, R["plat"], (48, 50, 52), rng, 0.08, 6)
    for gx in range(0, 64, 4):
        a[96:128, 128 + gx] *= 0.7
    steel(a, R["band"], rng, (58, 64, 70))
    corrug(a, R["house"], (176, 176, 164), rng, 6, True, 0.12)
    window(a, 8, 60, 40, 30)
    rect(a, 70, 70, 24, 70, (70, 74, 70))
    ao(a, R["house"], 3, 0.3)
    sh = tex(256, 64, (150, 146, 136))
    PAN, LAD = (0, 0, 192, 64), (192, 0, 64, 64)
    psolid(sh, PAN, (170, 166, 154), rng, 0.14, 26)
    for sx in range(0, 192, 16):
        sh[:, sx] *= 0.72
    pstreaks(sh, PAN, rng, 0.35)
    hoop_rows(sh, PAN, 3)
    ladder_tex(sh, LAD, 11)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    n, r, rot = 24, 3.0, PI / 24
    ring(base, 0, 0, 3.12, 3.12, 0, 0.8, n, R["found"], rot, urep=4)
    ring_flat(base, 0, 0, 3.0, 3.12, 0.8, n, R["found"], True, rot)
    ap = r * np.cos(PI / n)
    boxall(base, 1.2, 2.0, 0.9, 1.7, ap, ap + 0.6, R["band"], ("ny",))
    y0, y1, tile = 0.8, 14.4, 3.4
    ring(shaft, 0, 0, r, r, y0, y1, n, PAN, rot, urep=2, v0=0.0, v1=vr(y1, y0, tile))
    for y in (4.2, 7.6, 11.0):
        rr = r + 0.08
        ring(shaft, 0, 0, rr, rr, y - 0.15, y + 0.15, n, PAN, rot, urep=2, v0=vr(y - 0.15, y0, tile), v1=vr(y + 0.15, y0, tile))
    vb, vt = 0.0, vr(y1, y0, tile)
    Q(shaft, [(-0.25, y0, ap + 0.2), (0.25, y0, ap + 0.2), (0.25, y1, ap + 0.2), (-0.25, y1, ap + 0.2)], LAD, (0, 0, 1), 0, 1, vb, vt)
    Q(shaft, [(0.25, y0, ap + 0.2), (0.25, y0, ap - 0.05), (0.25, y1, ap - 0.05), (0.25, y1, ap + 0.2)], LAD, (1, 0, 0), 0, 0.2, vb, vt)
    Q(shaft, [(-0.25, y0, ap - 0.05), (-0.25, y0, ap + 0.2), (-0.25, y1, ap + 0.2), (-0.25, y1, ap - 0.05)], LAD, (-1, 0, 0), 0, 0.2, vb, vt)
    ring(top, 0, 0, 3.1, 3.1, 14.4, 14.55, n, R["band"], rot, urep=4)
    ring_flat(top, 0, 0, 3.0, 3.1, 14.55, n, R["band"], True, rot)
    ring_flat(top, 0, 0, 3.0, 3.1, 14.4, n, R["band"], False, rot)
    ring(top, 0, 0, 3.0, 1.5, 14.55, 15.8, n, R["roof"], rot, urep=2)
    cone(top, 0, 0, 1.5, 15.8, 17.0, n, R["roof"], rot, urep=2)
    cyl(top, (0, 16.9, 0), (0, 17.6, 0), 0.45, 12, R["pipe"])
    cyl(top, (0.3, 17.25, 0), (2.3, 17.25, 0), 0.13, 8, R["pipe"], (False, False))
    cyl(top, (2.3, 17.25, 0), (2.3, 15.3, 0), 0.13, 8, R["pipe"], (False, True))
    boxall(top, -2.8, -1.6, 14.6, 16.0, -0.7, 0.7, R["house"], ("ny",))
    ridge = 16.45
    for sgn in (-1, 1):
        Q(top, [(-2.9, 16.0, sgn * 0.8), (-1.5, 16.0, sgn * 0.8), (-1.5, ridge, 0), (-2.9, ridge, 0)], R["roof"], (0, 1, sgn))
    for sx, nx_ in ((-2.9, -1), (-1.5, 1)):
        P(top, [(sx, 16.0, -0.8), (sx, 16.0, 0.8), (sx, ridge, 0)], [(130, 10), (190, 10), (160, 40)], (nx_, 0, 0))
    boxall(top, -0.9, 0.9, 14.35, 14.48, ap, ap + 0.9, R["plat"])
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 3.4


def model_tank():
    rng = np.random.default_rng(13)
    a = tex(256, 256, (100, 110, 116))
    R = dict(found=(0, 0, 128, 32), steel=(128, 0, 128, 32), roof=(0, 32, 128, 128), rail=(128, 32, 128, 32), pipe=(128, 64, 128, 32), man=(128, 96, 64, 64), plat=(192, 96, 64, 32))
    conc(a, R["found"], rng, (126, 122, 114))
    steel(a, R["steel"], rng, (70, 76, 80))
    yy, xx = np.mgrid[0:128, 0:128]
    ang = np.arctan2(yy - 64, xx - 64)
    rad = np.hypot(yy - 64, xx - 64)
    roof = np.array([112, 116, 112], float)[None, None, :] * (1 + (pfbm(128, 128, rng, 14) - 0.5) * 0.3)[..., None]
    roof *= (1 - 0.3 * (np.abs(np.sin(ang * 8)) < 0.04))[..., None]
    roof *= (1 - 0.25 * (np.abs(((rad / 16) % 1) - 0.5) > 0.47))[..., None]
    a[32:160, 0:128] = roof
    solid(a, R["rail"], (200, 170, 40), rng, 0.08, 10)
    streaks(a, R["rail"], rng, 0.2)
    solid(a, R["pipe"], (150, 150, 140), rng, 0.06, 10)
    shd = 1 - 0.4 * np.abs(np.linspace(-1, 1, 32)) ** 2
    a[64:96, 128:256] *= shd[:, None, None]
    solid(a, R["man"], (96, 104, 108), rng, 0.1, 8)
    yy, xx = np.mgrid[0:64, 0:64]
    d = np.hypot(yy - 32, xx - 32)
    mm = a[96:160, 128:192]
    mm[d < 24] = (66, 70, 74)
    mm[(d >= 24) & (d < 28)] = (50, 52, 54)
    for k in range(12):
        bx, by = int(32 + 26 * np.cos(k * PI / 6)), int(32 + 26 * np.sin(k * PI / 6))
        mm[by - 1 : by + 1, bx - 1 : bx + 1] = (150, 150, 144)
    solid(a, R["plat"], (60, 62, 64), rng, 0.08, 6)
    for gx in range(0, 64, 4):
        a[96:128, 192 + gx] *= 0.65
    sh = tex(256, 64, (104, 118, 124))
    PAN, LAD = (0, 0, 192, 64), (192, 0, 64, 64)
    psolid(sh, PAN, (104, 118, 124), rng, 0.12, 18)
    for sx in (0, 96):
        sh[:, sx : sx + 2] *= 0.6
        sh[:, sx + 2 : sx + 3] *= 1.25
    for _ in range(40):
        px, py = int(rng.integers(2, 190)), int(rng.integers(2, 60))
        sh[py : py + int(rng.integers(6, 20)), px : px + 1] *= 0.62
    pstreaks(sh, PAN, rng, 0.3)
    hoop_rows(sh, PAN, 3)
    ladder_tex(sh, LAD, 10)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    n, r, rot = 24, 5.0, PI / 24
    ring(base, 0, 0, 5.15, 5.15, 0, 0.4, n, R["found"], rot, urep=6)
    ring_flat(base, 0, 0, 5.0, 5.15, 0.4, n, R["found"], True, rot)
    ap = r * np.cos(PI / n)
    for k in range(12):
        a0, a1 = 2 * PI * k / 12, 2 * PI * (k + 1) / 12
        c = (0.0, 1.4, ap + 0.07)
        pts = [(0.55 * np.sin(a0), 1.4 + 0.55 * np.cos(a0), ap + 0.07), (0.55 * np.sin(a1), 1.4 + 0.55 * np.cos(a1), ap + 0.07), c]
        uv = [(128 + 32 + 26 * np.sin(a0), 96 + 32 + 26 * np.cos(a0)), (128 + 32 + 26 * np.sin(a1), 96 + 32 + 26 * np.cos(a1)), (160, 128)]
        P(base, pts, uv, (0, 0, 1))
    y0, y1, tile = 0.4, 8.1, 2.57
    ring(shaft, 0, 0, r, r, y0, y1, n, PAN, rot, urep=4, v0=0.0, v1=vr(y1, y0, tile))
    for y in (2.97, 5.54):
        rr = r + 0.07
        ring(shaft, 0, 0, rr, rr, y - 0.1, y + 0.1, n, PAN, rot, urep=4, v0=vr(y - 0.1, y0, tile), v1=vr(y + 0.1, y0, tile))
    vb, vt = 0.0, vr(y1, y0, tile)
    zl = ap + 0.3
    Q(shaft, [(-1.3 - 0.25, y0, zl + 0.2), (-1.3 + 0.25, y0, zl + 0.2), (-1.3 + 0.25, y1, zl + 0.2), (-1.3 - 0.25, y1, zl + 0.2)], LAD, (0, 0, 1), 0, 1, vb, vt)
    Q(shaft, [(-1.05, y0, zl + 0.2), (-1.05, y0, zl - 0.05), (-1.05, y1, zl - 0.05), (-1.05, y1, zl + 0.2)], LAD, (1, 0, 0), 0, 0.2, vb, vt)
    Q(shaft, [(-1.55, y0, zl - 0.05), (-1.55, y0, zl + 0.2), (-1.55, y1, zl + 0.2), (-1.55, y1, zl - 0.05)], LAD, (-1, 0, 0), 0, 0.2, vb, vt)
    yt = 8.1
    ring(top, 0, 0, 5.05, 5.05, yt, yt + 0.3, n, R["steel"], rot, urep=6)
    ring(top, 0, 0, 4.95, 4.95, yt, yt + 0.3, n, R["steel"], rot, urep=6, inward=True)
    ring_flat(top, 0, 0, 4.95, 5.05, yt + 0.3, n, R["steel"], True, rot)
    ring(top, 0, 0, 4.95, 2.4, yt, yt + 0.5, n, R["roof"], rot, smooth=False)
    fan(top, 0, 0, 2.4, yt + 0.5, yt + 0.8, n, R["roof"], rot)
    for k in range(12):
        ang = rot + 2 * PI * k / 12
        px, pz = 4.9 * np.sin(ang), 4.9 * np.cos(ang)
        boxall(top, px - 0.04, px + 0.04, yt + 0.3, yt + 1.2, pz - 0.04, pz + 0.04, R["rail"], ("ny",))
    ring(top, 0, 0, 4.95, 4.95, yt + 1.15, yt + 1.22, n, R["rail"], rot, urep=6)
    ring(top, 0, 0, 4.88, 4.88, yt + 1.15, yt + 1.22, n, R["rail"], rot, urep=6, inward=True)
    ring_flat(top, 0, 0, 4.88, 4.95, yt + 1.22, n, R["rail"], True, rot)
    cyl(top, (0.8, yt + 0.5, 0.6), (0.8, yt + 1.1, 0.6), 0.7, 12, R["pipe"], (False, True))
    cyl(top, (-1.2, yt + 0.55, -1.0), (-1.2, yt + 1.5, -1.0), 0.12, 8, R["pipe"], (False, True))
    cyl(top, (-2.2, yt + 0.4, 0.5), (-2.2, yt + 1.3, 0.5), 0.1, 8, R["pipe"], (False, True))
    boxall(top, -1.7, -0.9, yt - 0.05, yt + 0.05, ap - 0.3, ap + 0.9, R["plat"])
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 2.57


SPECS = {
    "tenement": dict(wall=("plaster", (208, 186, 140)), trim=(232, 224, 204), frame=(238, 234, 224), win="plain", plinth=(134, 120, 104)),
    "block": dict(wall=("panel", (178, 178, 170)), trim=(198, 198, 190), frame=(224, 224, 220), win="plain", plinth=(120, 118, 112)),
    "house": dict(wall=("plaster", (226, 208, 172)), trim=(240, 236, 226), frame=(240, 238, 232), win="shutters", plinth=(150, 140, 126)),
    "office": dict(wall=("panel", (92, 104, 118)), trim=(130, 136, 144), frame=(60, 64, 70), win="ribbon", plinth=(84, 88, 94)),
    "shop": dict(wall=("brick", (152, 92, 68), (176, 164, 146)), trim=(214, 206, 188), frame=(60, 76, 70), win="plain", plinth=(110, 98, 90)),
    "school": dict(wall=("brick", (200, 162, 96), (190, 176, 150)), trim=(226, 220, 204), frame=(232, 230, 222), win="grid", plinth=(130, 116, 100)),
    "church": dict(wall=("stone", (170, 162, 150), (140, 132, 122)), trim=(190, 182, 170), frame=(70, 60, 52), win="arched", plinth=(120, 114, 106)),
    "industrial": dict(wall=("panel", (152, 150, 142)), trim=(176, 174, 166), frame=(74, 80, 84), win="strip", plinth=(108, 106, 100)),
    "warehouse": dict(wall=("metal", (144, 156, 144)), trim=(120, 126, 120), frame=(70, 76, 80), win="strip", plinth=(112, 110, 104)),
    "garage": dict(wall=("brick", (160, 142, 120), (184, 174, 156)), trim=(190, 184, 170), frame=(92, 98, 100), win="plain", plinth=(112, 108, 100)),
    "barn": dict(wall=("wood", (122, 86, 58)), trim=(196, 186, 168), frame=(210, 204, 190), win="plain", plinth=(96, 86, 72)),
}
CW, CH = 256, 192


def f_wall(spec, rng):
    a = np.zeros((CH, CW, 3))
    r = (0, 0, CW, CH)
    kind, col = spec["wall"][0], spec["wall"][1]
    if kind == "plaster":
        psolid(a, r, col, rng, 0.1, 40)
        a *= 1 + rng.normal(0, 0.02, (CH, CW, 1))
    elif kind == "brick":
        pbrick(a, r, col, spec["wall"][2], rng, 16, 6, 0.14, 0.2)
    elif kind == "stone":
        pbrick(a, r, col, spec["wall"][2], rng, 32, 16, 0.1, 0.22)
    elif kind == "panel":
        psolid(a, r, col, rng, 0.1, 50)
        a[:, 0:2] *= 0.7
        a[0:2] *= 0.75
        a[94:96] *= 0.82
        a[:, 126:128] *= 0.88
    elif kind == "metal":
        pcorrug(a, r, col, rng, 8, True, 0.22, 0.1)
    elif kind == "wood":
        psolid(a, r, col, rng, 0.1, 30)
        g = np.repeat(pnoise(8, CW, 4, rng), 24, axis=0)
        a *= (1 + (g - 0.5) * 0.35)[..., None]
        for px in range(0, CW, 16):
            a[:, px] *= 0.62
        a *= (0.88 + 0.24 * (np.sin(np.arange(CW) // 16 * 12.9898) % 1))[None, :, None]
    pstreaks(a, r, rng, {"plaster": 0.06, "panel": 0.1, "metal": 0.12}.get(kind, 0.1))
    return a


def f_band(a, y, h, col, rng):
    a[y : y + h] = np.array(col, float) * (1 + rng.normal(0, 0.02, (h, CW, 1)))
    a[y] *= 1.15
    a[y + h - 1] *= 0.8
    if y + h + 6 <= CH:
        a[y + h : y + h + 6] *= np.linspace(0.7, 1.0, 6)[:, None, None]


def f_win(a, wall0, x, y, w, h, spec, style=None, panes=2, rows=2):
    style = style or spec["win"]
    trim = np.array(spec["trim"], float)
    frame = spec["frame"]
    if style == "arched":
        a[y - 10 : y + h + 12, x - 8 : x + w + 8] = trim * 0.95
        window(a, x, y, w, h, frame, 1, 3)
        yy, xx = np.mgrid[0:h, 0:w]
        cx = w / 2
        out = (yy < w / 2) & ((xx - cx) ** 2 + (yy - w / 2) ** 2 > (w / 2) ** 2)
        sub = a[y : y + h, x : x + w]
        sub[out] = trim * 0.95
        a[y + h : y + h + 6, x - 8 : x + w + 8] = trim * 0.9
        return
    pad = 6
    a[y - pad : y + h + pad, x - pad : x + w + pad] = trim
    a[y - pad : y - pad + 2, x - pad : x + w + pad] *= 1.1
    if style == "shutters":
        sw = max(10, w // 3)
        for sx in (x - pad - sw, x + w + pad):
            a[y - pad : y + h + pad, sx : sx + sw] = (64, 96, 72)
            for yy in range(y - pad, y + h + pad, 5):
                a[yy : yy + 1, sx : sx + sw] *= 0.7
    window(a, x, y, w, h, frame, panes, rows)
    a[y + h + pad : y + h + pad + 4, x - pad - 4 : x + w + pad + 4] = trim * 1.05
    a[y + h + pad + 4 : y + h + pad + 8, x - pad - 4 : x + w + pad + 4] *= 0.7


def f_door(a, x, y, w, h, col, trim, glass=False, arch=False):
    a[y - 6 : y + h, x - 8 : x + w + 8] = trim
    a[y : y + h, x : x + w] = col
    for dx in (0, w // 2):
        a[y + 8 : y + h // 2 - 4, x + dx + 6 : x + dx + w // 2 - 6] = np.array(col, float) * 0.78
        a[y + h // 2 + 4 : y + h - 8, x + dx + 6 : x + dx + w // 2 - 6] = np.array(col, float) * 0.78
    if glass:
        a[y + 8 : y + h // 2, x + 6 : x + w - 6] = (70, 96, 110)
    a[y : y + h, x + w // 2 - 1 : x + w // 2 + 1] = (24, 24, 24)
    a[y + h // 2 : y + h // 2 + 3, x + w // 2 + 6 : x + w // 2 + 14] = (210, 190, 120)
    a[y + h : y + h + 5, x - 12 : x + w + 12] = (130, 124, 116)


def f_roller(a, x, y, w, h, col, trim):
    a[y - 5 : y + h, x - 6 : x + w + 6] = trim
    d = a[y : y + h, x : x + w]
    d[:] = col
    for yy in range(0, h, 5):
        d[yy] *= 0.78
        d[yy + 1 : yy + 2] *= 1.1
    a[y + h - 4 : y + h, x : x + w] = (200, 170, 40)
    a[y + h : y + h + 4, x - 8 : x + w + 8] = (118, 114, 106)


def f_shop(a, x, y, w, h, trim, rng, awning):
    a[y - 4 : y + h + 4, x - 6 : x + w + 6] = trim * 0.7
    glass = np.array((50, 76, 90), float) * (1 + np.linspace(0, 0.6, h))[:, None, None]
    a[y : y + h, x : x + w] = glass
    yy, xx = np.mgrid[0:h, 0:w]
    d = (xx + yy * 0.7) % 90
    a[y : y + h, x : x + w][(d > 20) & (d < 36)] *= 1.18
    for mx in range(x + w // 3, x + w, w // 3):
        a[y : y + h, mx - 2 : mx + 2] = trim * 0.8
    a[y + h // 2 - 2 : y + h // 2 + 2, x : x + w] = trim * 0.8
    dx = x + w // 2 - 22
    a[y + 6 : y + h, dx : dx + 44] = (44, 40, 38)
    a[y + 10 : y + h - 20, dx + 6 : dx + 38] = (70, 96, 110)
    for sx in range(x - 6, x + w + 6, 16):
        c = awning if (sx // 16) % 2 == 0 else (230, 226, 214)
        a[max(0, y - 30) : y - 6, sx : sx + 16] = c
    a[max(0, y - 30) : y - 6] *= np.linspace(1.05, 0.75, y - 6 - max(0, y - 30))[:, None, None]
    a[y - 6 : y - 2, x - 6 : x + w + 6] *= 0.65


def f_balcony(a, wall0, x, spec, rng, loggia=False):
    trim = np.array(spec["trim"], float)
    if loggia:
        a[40 : 176, x - 70 : x + 70] = np.array(spec["wall"][1], float) * 0.5
    window(a, x - 32, 52, 64, 120, spec["frame"], 1, 3)
    a[168:182, x - 90 : x + 90] = trim * 1.05
    a[182:192, x - 90 : x + 90] = trim * 0.8
    a[158:168, x - 90 : x + 90] = trim * 0.95
    for bx in range(x - 86, x + 88, 9):
        a[122:158, bx : bx + 3] = (46, 48, 50)
    a[118:124, x - 90 : x + 90] = (60, 62, 64)


def f_vent(a, x, y, w, h):
    a[y : y + h, x : x + w] = (50, 52, 54)
    for yy in range(y + 2, y + h - 1, 4):
        a[yy : yy + 2, x + 2 : x + w - 2] = (140, 140, 134)


def paint_cell(cls, col, row, rng):
    spec = SPECS[cls]
    a = f_wall(spec, rng)
    wall0 = a.copy()
    kind = spec["win"]
    trim = np.array(spec["trim"], float)
    if row == 0:
        a[168:192] = np.array(spec["plinth"], float) * (1 + rng.normal(0, 0.03, (24, CW, 1)))
        a[168:170] *= 1.15
        f_band(a, 0, 8, spec["trim"], rng)
    elif row == 1:
        f_band(a, 176, 10, spec["trim"], rng)
    if row == 2:
        if col == 1:
            f_vent(a, 100, 70, 56, 36)
        elif col == 2:
            a[0:192, 30:38] = (92, 96, 100)
            a[0:192, 30:32] *= 1.25
            for yy in range(20, 192, 60):
                a[yy : yy + 6, 28:40] = (60, 62, 64)
        elif col == 3:
            a[70:116, 100:150] = (120, 122, 118)
            a[70:72, 100:150] *= 0.7
        return a
    if col == 3:
        return a
    ground = row == 0
    wy = 74 if ground else 52
    wh = 70 if ground else 84
    if kind == "ribbon":
        for cx in range(0, CW, 64):
            f_win(a, wall0, cx + 4, 40 if not ground else 60, 56, 92 if not ground else 80, spec, "plain", 1, 2) if False else None
        gl = 40 if not ground else 56
        ghh = 100 if not ground else 90
        if col == 0:
            window(a, 0, gl, 256, ghh, spec["frame"], 4, 2)
        elif col == 1:
            window(a, 0, gl, 256, ghh, spec["frame"], 2, 1)
        elif col == 2:
            if ground:
                f_door(a, 88, 60, 80, 108, (60, 70, 80), spec["trim"], True)
            else:
                window(a, 0, 20, 256, 150, spec["frame"], 8, 3)
        return a
    if kind == "strip":
        if col == 0:
            window(a, 0, 28 if not ground else 40, 256, 40, spec["frame"], 8, 1)
        elif col == 1:
            window(a, 0, 28 if not ground else 40, 256, 40, spec["frame"], 4, 1)
            window(a, 0, 100 if not ground else 108, 256, 40, spec["frame"], 4, 1)
        elif col == 2:
            if ground:
                if cls == "warehouse":
                    f_roller(a, 28, 24, 200, 144, (176, 168, 150), spec["trim"])
                else:
                    f_door(a, 96, 70, 64, 98, (82, 96, 88), spec["trim"])
            else:
                f_vent(a, 40, 50, 176, 70)
        return a
    if cls == "garage" and col == 2:
        if ground:
            f_roller(a, 30, 36, 196, 132, (196, 190, 176), spec["trim"])
            a[56:76, 40:216] = (70, 96, 110)
        else:
            f_win(a, wall0, 100, 52, 56, 84, spec, "plain", 2, 2)
        return a
    if cls == "barn" and col == 2:
        if ground:
            a[30:172, 24:232] = (86, 58, 38)
            for px in range(24, 232, 16):
                a[30:172, px] *= 0.7
            a[30:36, 24:232] = trim
            a[166:172, 24:232] = trim
            a[30:172, 24:28] = trim
            a[30:172, 228:232] = trim
            a[30:172, 126:130] = (30, 24, 20)
            for t in range(0, 142, 2):
                xx = 28 + int(t * 98 / 142)
                a[30 + t, 28 + int(t * 98 / 142) : 28 + int(t * 98 / 142) + 3] = trim
                a[30 + t, 228 - int(t * 98 / 142) - 3 : 228 - int(t * 98 / 142)] = trim
        else:
            a[50:130, 80:176] = (86, 58, 38)
            a[50:56, 80:176] = trim
            a[124:130, 80:176] = trim
            a[50:130, 80:84] = trim
            a[50:130, 172:176] = trim
            a[50:130, 126:130] = (30, 24, 20)
        return a
    if cls == "church" and col == 2:
        if ground:
            a[30:172, 80:176] = trim * 0.9
            yy, xx = np.mgrid[0:142, 0:96]
            arch = (yy < 48) & ((xx - 48) ** 2 + (yy - 48) ** 2 > 48**2)
            s = a[30:172, 80:176]
            s[arch] = wall0[30:172, 80:176][arch]
            a[70:172, 96:160] = (66, 44, 28)
            for px in range(96, 160, 16):
                a[70:172, px : px + 2] = (36, 24, 14)
            a[168:176, 70:186] = (130, 124, 116)
        else:
            yy, xx = np.mgrid[0:96, 0:96]
            d = np.hypot(yy - 48, xx - 48)
            s = a[40:136, 80:176]
            s[d < 46] = trim
            s[d < 38] = (60, 90, 120)
            for k in range(8):
                ang = k * PI / 4
                for t in range(0, 38):
                    s[int(48 + t * np.sin(ang)), int(48 + t * np.cos(ang))] = trim
        return a
    if cls == "school" and col == 2 and ground:
        f_door(a, 76, 50, 104, 118, (86, 70, 54), spec["trim"], True)
        return a
    if col == 2:
        if ground:
            if cls == "shop":
                f_shop(a, wall0, 14, 52, 228, 110, trim, (170, 50, 44), ) if False else f_shop(a, 14, 62, 228, 104, trim, rng, (170, 50, 44))
            else:
                f_door(a, 96, 52, 64, 116, (96, 70, 48) if cls != "block" else (84, 90, 96), spec["trim"], cls in ("block", "tenement"))
        else:
            f_balcony(a, wall0, 128, spec, rng, loggia=cls == "block")
        return a
    ww = 70 if kind != "grid" else 120
    wh2 = wh if kind != "grid" else 90
    if kind == "arched":
        wh2 = 120
    if col == 0:
        f_win(a, wall0, 128 - ww // 2, wy if kind != "arched" else 40, ww, wh2, spec, kind if kind in ("shutters", "arched") else "plain", 2 if kind != "grid" else 4, 2 if kind != "grid" else 3)
    else:
        w2 = 56 if kind != "grid" else 100
        for cx in (64, 192):
            f_win(a, wall0, cx - w2 // 2, wy if kind != "arched" else 40, w2, wh2, spec, kind if kind in ("shutters", "arched") else "plain", 2 if kind != "grid" else 3, 2 if kind != "grid" else 3)
    return a


def make_facade(cls):
    rng = np.random.default_rng(100 + CLASSES.index(cls))
    atlas = np.zeros((CH * 3, CW * 4, 3))
    for row in range(3):
        for col in range(4):
            c = paint_cell(cls, col, row, np.random.default_rng(rng.integers(1, 10**9)))
            if row < 2:
                c = c * 1.0
            atlas[row * CH : (row + 1) * CH, col * CW : (col + 1) * CW] = c
    return atlas


def roof_tiles(col, rng, slate=False):
    a = np.zeros((256, 256, 3))
    yy, xx = np.mgrid[0:256, 0:256]
    th, tw = (16, 32)
    row = yy // th
    xs = (xx + (row % 2) * (tw // 2) + (rng.integers(0, 3) if slate else 0)) % 256
    c = xs // tw
    t = (((row * 73856093) ^ (c * 19349663)) % 97) / 97.0 - 0.5
    ly, lx = yy % th, xs % tw
    base = np.array(col, float)[None, None, :] * (1 + t * (0.1 if slate else 0.2))[..., None]
    shade = 0.74 + 0.3 * (ly / (th - 1))
    shade = shade * (1 - 0.3 * (lx < 2)) * (1 - 0.25 * (ly > th - 3))
    a = base * shade[..., None]
    a *= (1 + (pfbm(256, 256, rng, 40) - 0.5) * 0.35)[..., None]
    moss = np.clip(pfbm(256, 256, rng, 30) - 0.62, 0, 1) * 3
    a = a * (1 - moss[..., None] * 0.5) + np.array((70, 92, 52)) * moss[..., None] * 0.5
    return a


def roof_metal(col, rng, kind):
    a = np.zeros((256, 256, 3))
    if kind == "standing":
        pcorrug(a, (0, 0, 256, 256), col, rng, 32, True, 0.06, 0.1)
        for sx in range(0, 256, 32):
            a[:, sx : sx + 2] *= 0.6
            a[:, sx + 2 : sx + 3] *= 1.3
    else:
        pcorrug(a, (0, 0, 256, 256), col, rng, 16, True, 0.28, 0.2)
        blob = np.clip(pfbm(256, 256, rng, 36) - 0.55, 0, 1) * 4
        a = a * (1 - blob[..., None] * 0.8) + np.array((124, 66, 38)) * blob[..., None] * 0.8
    for yy in (0, 128):
        a[yy : yy + 1] *= 0.75
    pstreaks(a, (0, 0, 256, 256), rng, 0.2)
    return a


def roof_flat(kind, rng):
    a = np.zeros((256, 256, 3))
    if kind == "tar":
        psolid(a, (0, 0, 256, 256), (58, 58, 60), rng, 0.18, 30)
        for yy in range(0, 256, 64):
            a[yy : yy + 2] *= 0.6
            a[yy + 2 : yy + 3] *= 1.2
        blob = np.clip(pfbm(256, 256, rng, 40) - 0.55, 0, 1) * 3
        a = a * (1 - blob[..., None] * 0.5) + np.array((92, 90, 86)) * blob[..., None] * 0.5
    else:
        psolid(a, (0, 0, 256, 256), (150, 142, 130), rng, 0.2, 6)
        g = rng.random((256, 256))
        a *= (0.75 + 0.5 * g)[..., None]
        a *= (1 + (pfbm(256, 256, rng, 36) - 0.5) * 0.3)[..., None]
    return a


def roof_copper(rng):
    a = np.zeros((256, 256, 3))
    psolid(a, (0, 0, 256, 256), (88, 148, 126), rng, 0.15, 26)
    for sx in range(0, 256, 32):
        a[:, sx : sx + 2] *= 0.65
        a[:, sx + 2 : sx + 3] *= 1.25
    blob = np.clip(pfbm(256, 256, rng, 30) - 0.5, 0, 1) * 3
    a = a * (1 - blob[..., None] * 0.6) + np.array((120, 84, 56)) * blob[..., None] * 0.35
    pstreaks(a, (0, 0, 256, 256), rng, 0.2)
    return a


def make_roof(name):
    rng = np.random.default_rng(300 + ROOFS.index(name))
    if name == "tiles_red":
        return roof_tiles((176, 82, 58), rng)
    if name == "tiles_brown":
        return roof_tiles((118, 76, 56), rng)
    if name == "slate":
        return roof_tiles((84, 92, 104), rng, True)
    if name == "metal_grey":
        return roof_metal((140, 146, 150), rng, "standing")
    if name == "metal_rust":
        return roof_metal((150, 104, 84), rng, "corr")
    if name == "flat_tar":
        return roof_flat("tar", rng)
    if name == "flat_gravel":
        return roof_flat("gravel", rng)
    return roof_copper(rng)


def part_chimney_stack():
    rng = np.random.default_rng(21)
    a = tex(128, 128, (120, 100, 90))
    R = dict(brick=(0, 0, 64, 64), cap=(64, 0, 64, 32), pot=(64, 32, 32, 32), flash=(96, 32, 32, 32))
    brick(a, R["brick"], (150, 80, 58), (170, 158, 140), rng, 8, 4)
    streaks(a, R["brick"], rng, 0.35)
    conc(a, R["cap"], rng, (146, 142, 132))
    solid(a, R["pot"], (150, 78, 52), rng, 0.15, 6)
    steel(a, R["flash"], rng, (110, 112, 114), False)
    m = Mesh()
    box(m, -0.35, 0.35, 0.0, 1.5, -0.35, 0.35, {"pz": R["brick"], "nz": R["brick"], "px": R["brick"], "nx": R["brick"]})
    boxall(m, -0.4, 0.4, -0.02, 0.18, -0.4, 0.4, R["flash"], ("ny",))
    boxall(m, -0.45, 0.45, 1.5, 1.62, -0.45, 0.45, R["cap"])
    for x in (-0.15, 0.15):
        cyl(m, (x, 1.62, 0), (x, 1.98, 0), 0.1, 8, R["pot"], (False, True))
    return m, a, 128


def part_vent():
    rng = np.random.default_rng(22)
    a = tex(128, 128, (100, 100, 100))
    R = dict(steel=(0, 0, 64, 64), vent=(64, 0, 64, 64))
    steel(a, R["steel"], rng, (92, 98, 104))
    corrug(a, R["vent"], (112, 72, 56), rng, 6, False, 0.25)
    m = Mesh()
    boxall(m, -0.4, 0.4, 0.0, 0.2, -0.4, 0.4, R["steel"], ("ny",))
    cyl(m, (0, 0.2, 0), (0, 0.55, 0), 0.22, 12, R["steel"], (False, False))
    ring(m, 0, 0, 0.36, 0.36, 0.55, 0.95, 12, R["vent"])
    ring_flat(m, 0, 0, 0.22, 0.36, 0.55, 12, R["vent"], False)
    ring(m, 0, 0, 0.36, 0.12, 0.95, 1.15, 12, R["vent"], smooth=False)
    fan(m, 0, 0, 0.12, 1.15, 1.2, 12, R["vent"])
    return m, a, 128


def part_dormer():
    rng = np.random.default_rng(23)
    a = tex(128, 128, (200, 190, 170))
    R = dict(front=(0, 0, 64, 64), side=(64, 0, 32, 32), roof=(64, 32, 64, 64), trim=(96, 0, 32, 32))
    psolid(a, R["front"], (222, 206, 172), rng, 0.08, 20)
    window(a, 14, 14, 36, 36, (236, 232, 222), 2, 2)
    a[48:54, 8:56] = (200, 194, 180)
    psolid(a, R["side"], (210, 194, 160), rng, 0.08, 12)
    roof = roof_tiles((176, 82, 58), rng)
    a[32:96, 64:128] = roof[::4, ::4]
    psolid(a, R["trim"], (236, 230, 218), rng, 0.05, 8)
    m = Mesh()
    w2, d, wl, rg = 0.75, 1.6, 1.1, 1.65
    P(m, [(-w2, 0, 0), (w2, 0, 0), (w2, wl, 0), (0, rg, 0), (-w2, wl, 0)], [(2, 62), (62, 62), (62, 22), (32, 2), (2, 22)], (0, 0, 1))
    for sx, nx_ in ((-w2, -1), (w2, 1)):
        Q(m, [(sx, 0, 0), (sx, 0, -d), (sx, wl, -d), (sx, wl, 0)], R["side"], (nx_, 0, 0))
    for sgn in (-1, 1):
        Q(m, [(sgn * (w2 + 0.1), wl - 0.05, 0.1), (sgn * 0.0, rg + 0.05, 0.1), (sgn * 0.0, rg + 0.05, -d), (sgn * (w2 + 0.1), wl - 0.05, -d)], R["roof"], (sgn, 1, 0))
    return m, a, 128


def part_skylight():
    rng = np.random.default_rng(24)
    a = tex(128, 128, (100, 100, 100))
    R = dict(frame=(0, 0, 64, 32), glass=(0, 32, 128, 96))
    steel(a, R["frame"], rng, (96, 100, 104), False)
    g = V(a, R["glass"])
    t = np.linspace(0, 1, 96)[:, None, None]
    g[:] = np.array((50, 80, 98)) * (1 - t) + np.array((150, 180, 192)) * t
    yy, xx = np.mgrid[0:96, 0:128]
    g[((xx + yy) % 70 > 20) & ((xx + yy) % 70 < 34)] *= 1.15
    g[:, 62:66] = (96, 100, 104)
    g[46:50] = (96, 100, 104)
    m = Mesh()
    w2, d = 0.6, 0.9
    boxall(m, -w2 - 0.08, w2 + 0.08, 0.0, 0.18, -d - 0.08, d + 0.08, R["frame"], ("ny", "py"))
    Q(m, [(-w2, 0.18, d), (w2, 0.18, d), (w2, 0.45, -d), (-w2, 0.45, -d)], R["glass"], (0, 1, 0.3))
    Q(m, [(-w2, 0.18, d), (w2, 0.18, d), (w2, 0.18, d), (-w2, 0.18, d)], R["frame"], (0, 0, 1)) if False else None
    Q(m, [(w2, 0.0, d), (w2, 0.0, -d), (w2, 0.45, -d), (w2, 0.18, d)], R["frame"], (1, 0, 0)) if False else None
    for sx, nx_ in ((-w2, -1), (w2, 1)):
        P(m, [(sx, 0.18, d), (sx, 0.18, -d), (sx, 0.45, -d)], [(2, 2), (30, 2), (30, 30)], (nx_, 0, 0))
    Q(m, [(-w2, 0.0, -d), (w2, 0.0, -d), (w2, 0.45, -d), (-w2, 0.45, -d)], R["frame"], (0, 0, -1))
    return m, a, 128


def part_ac():
    rng = np.random.default_rng(25)
    a = tex(128, 128, (200, 200, 196))
    R = dict(front=(0, 0, 64, 64), side=(64, 0, 32, 64), top=(96, 0, 32, 32), foot=(96, 32, 32, 32))
    psolid(a, R["front"], (206, 208, 204), rng, 0.05, 12)
    yy, xx = np.mgrid[0:64, 0:64]
    d = np.hypot(yy - 32, xx - 32)
    f = a[0:64, 0:64]
    f[d < 28] = (60, 62, 64)
    f[(d >= 28) & (d < 31)] = (150, 152, 150)
    for rr in range(6, 26, 5):
        f[(d >= rr) & (d < rr + 1)] = (110, 112, 110)
    for k in range(4):
        ang = k * PI / 4
        for t in range(-26, 27):
            f[int(32 + t * np.sin(ang)), int(32 + t * np.cos(ang))] = (110, 112, 110)
    psolid(a, R["side"], (196, 198, 194), rng, 0.05, 12)
    for yy2 in range(8, 56, 4):
        a[yy2 : yy2 + 1, 64:96] *= 0.7
    psolid(a, R["top"], (186, 188, 184), rng, 0.06, 8)
    solid(a, R["foot"], (46, 48, 50), rng, 0.1, 6)
    m = Mesh()
    box(m, -0.5, 0.5, 0.12, 0.88, -0.2, 0.2, {"pz": R["front"], "px": R["side"], "nx": R["side"], "py": R["top"], "nz": R["side"]})
    for x in (-0.38, 0.38):
        boxall(m, x - 0.06, x + 0.06, 0.0, 0.12, -0.15, 0.15, R["foot"], ("ny",))
    cyl(m, (0.4, 0.3, -0.2), (0.4, 0.3, -0.5), 0.025, 6, R["foot"], (False, True))
    cyl(m, (0.3, 0.3, -0.2), (0.3, 0.3, -0.5), 0.015, 6, R["foot"], (False, True))
    return m, a, 128


def part_antenna():
    rng = np.random.default_rng(26)
    a = tex(128, 128, (150, 150, 150))
    R = dict(metal=(0, 0, 64, 64), base=(64, 0, 64, 64))
    solid(a, R["metal"], (160, 162, 164), rng, 0.08, 6)
    a[0:64, 28:36] *= 1.25
    steel(a, R["base"], rng, (70, 72, 76), False)
    m = Mesh()
    boxall(m, -0.2, 0.2, 0.0, 0.06, -0.2, 0.2, R["base"], ("ny",))
    cyl(m, (0, 0.06, 0), (0, 3.2, 0), 0.025, 6, R["metal"], (False, True))
    cyl(m, (0, 2.9, -0.55), (0, 2.9, 0.55), 0.012, 6, R["metal"], (True, True))
    for i, (y, l) in enumerate([(2.9, 0.5), (2.55, 0.46), (2.25, 0.42), (1.95, 0.38), (1.65, 0.34), (1.35, 0.3)]):
        cyl(m, (-l, y, 0.0), (l, y, 0.0), 0.012, 6, R["metal"], (True, True))
    for sx in (-0.5, 0.5):
        cyl(m, (0, 0.8, 0), (sx, 0.06, sx * 0.4), 0.008, 4, R["metal"], (False, False))
    return m, a, 128




def steel_tex(w, h, rng, col=(150, 154, 156)):
    a = tex(w, h, col)
    psolid(a, (0, 0, w, h), col, rng, 0.1, 14)
    pstreaks(a, (0, 0, w, h), rng, 0.15)
    return a


def corners(n, r, y, rot=PI / 4):
    return [(r * np.sin(rot + 2 * PI * j / n), y, r * np.cos(rot + 2 * PI * j / n)) for j in range(n)]


def lattice(m, ys, rs, reg, n=4, leg_r=0.07, br_r=0.035, x_brace=True):
    for i in range(len(ys) - 1):
        c0, c1 = corners(n, rs[i], ys[i]), corners(n, rs[i + 1], ys[i + 1])
        for j in range(n):
            k = (j + 1) % n
            cyl(m, c0[j], c1[j], leg_r, 4, reg, (False, False))
            cyl(m, c0[j], c0[k], br_r, 4, reg, (False, False))
            cyl(m, c0[j], c1[k], br_r, 4, reg, (False, False))
            if x_brace:
                cyl(m, c0[k], c1[j], br_r, 4, reg, (False, False))
    c = corners(n, rs[-1], ys[-1])
    for j in range(n):
        cyl(m, c[j], c[(j + 1) % n], br_r, 4, reg, (False, False))


def insulator(m, x, y, z, length, reg):
    for k in range(4):
        y0 = y - length * k / 4
        cyl(m, (x, y0 - 0.02, z), (x, y0 - length / 4, z), 0.06, 8, reg, (False, False), 0.085)
    cyl(m, (x, y, z), (x, y + 0.08, z), 0.03, 6, reg, (True, True))


def model_power_tower():
    rng = np.random.default_rng(31)
    a = tex(128, 128, (150, 154, 156))
    R = dict(steel=(0, 0, 64, 64), ins=(64, 0, 64, 64), conc=(0, 64, 64, 64))
    psolid(a, R["steel"], (150, 154, 156), rng, 0.1, 10)
    psolid(a, R["ins"], (116, 70, 48), rng, 0.15, 8)
    a[0:64, 64:128] *= (1 + 0.2 * np.sin(np.arange(64) * 0.8))[:, None, None]
    conc(a, R["conc"], rng, (140, 136, 128))
    sh = steel_tex(128, 128, rng)
    S = (0, 0, 128, 128)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    for sx in (-1, 1):
        for sz in (-1, 1):
            boxall(base, sx * 2.2 - 0.45, sx * 2.2 + 0.45, 0, 0.8, sz * 2.2 - 0.45, sz * 2.2 + 0.45, R["conc"], ("ny",))
    ys = [0.8 + 3.5 * i for i in range(7)]
    rs = [2.2 * 1.4142 * (1 - 0.68 * i / 6) for i in range(7)]
    lattice(shaft, ys, rs, S)
    y0 = ys[-1]
    r0 = rs[-1]
    ys2 = [y0, y0 + 4.0, y0 + 8.2]
    rs2 = [r0, r0 * 0.8, r0 * 0.62]
    lattice(top, ys2, rs2, R["steel"], x_brace=False)
    for yy, hw in ((y0 + 3.2, 5.2), (y0 + 7.0, 4.2)):
        cyl(top, (-hw, yy, 0), (hw, yy, 0), 0.09, 4, R["steel"], (False, False))
        cyl(top, (-hw, yy, 0), (0, yy + 0.9, 0), 0.05, 4, R["steel"], (False, False))
        cyl(top, (hw, yy, 0), (0, yy + 0.9, 0), 0.05, 4, R["steel"], (False, False))
        for sx in (-1, 1):
            insulator(top, sx * hw, yy, 0, 1.6, R["ins"])
        insulator(top, 0, yy, 0, 1.6, R["ins"])
    cyl(top, (0, y0 + 8.2, 0), (0, y0 + 9.6, 0), 0.05, 4, R["steel"], (False, True))
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 3.5


def model_mast():
    rng = np.random.default_rng(32)
    a = tex(128, 128, (150, 154, 156))
    R = dict(steel=(0, 0, 64, 64), red=(64, 0, 32, 32), white=(96, 0, 32, 32), conc=(0, 64, 64, 64), dish=(64, 64, 64, 64), cab=(64, 32, 64, 32))
    psolid(a, R["steel"], (150, 154, 156), rng, 0.1, 10)
    psolid(a, R["red"], (190, 50, 40), rng, 0.08, 8)
    psolid(a, R["white"], (220, 218, 210), rng, 0.05, 8)
    conc(a, R["conc"], rng, (140, 136, 128))
    psolid(a, R["dish"], (226, 226, 222), rng, 0.05, 10)
    solid(a, R["cab"], (120, 126, 120), rng, 0.08, 8)
    sh = steel_tex(128, 128, rng)
    S = (0, 0, 128, 128)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    boxall(base, -1.6, 1.6, 0, 0.35, -1.6, 1.6, R["conc"], ("ny",))
    boxall(base, 1.8, 3.6, 0, 2.2, -1.0, 1.0, R["cab"], ("ny",))
    ys = [0.35 + 3.9 * i for i in range(9)]
    rs = [1.0 - 0.45 * i / 8 for i in range(9)]
    lattice(shaft, ys, rs, S, n=3, leg_r=0.06, br_r=0.03)
    y0 = ys[-1]
    cyl(top, (0, y0, 0), (0, y0 + 4.5, 0), 0.05, 6, R["steel"], (False, True))
    for k in range(3):
        a0 = 2 * PI * k / 3
        px, pz = 0.8 * np.sin(a0), 0.8 * np.cos(a0)
        box(top, px - 0.2, px + 0.2, y0 + 0.5, y0 + 2.1, pz - 0.05, pz + 0.05, {"pz": R["dish"], "nz": R["dish"], "px": R["steel"], "nx": R["steel"], "py": R["steel"]})
    cyl(top, (0.4, y0 + 2.8, 0), (0.4, y0 + 2.8, 0.25), 0.4, 12, R["dish"], (True, True))
    for i, yy in enumerate((y0 + 3.0, y0 + 3.6, y0 + 4.2)):
        cyl(top, (0, yy, 0), (0, yy + 0.3, 0), 0.07, 6, R["red"] if i % 2 == 0 else R["white"], (True, True))
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 3.9


def model_crane():
    rng = np.random.default_rng(33)
    a = tex(128, 128, (210, 170, 40))
    R = dict(yel=(0, 0, 64, 64), conc=(0, 64, 64, 64), cab=(64, 0, 64, 32), dark=(64, 32, 64, 32), glass=(64, 64, 64, 32))
    psolid(a, R["yel"], (214, 170, 40), rng, 0.1, 10)
    streaks(a, R["yel"], rng, 0.3)
    conc(a, R["conc"], rng, (132, 128, 120))
    solid(a, R["cab"], (214, 170, 40), rng, 0.08, 8)
    solid(a, R["dark"], (56, 58, 60), rng, 0.1, 6)
    solid(a, R["glass"], (60, 88, 104), rng, 0.08, 6)
    sh = tex(128, 128, (214, 170, 40))
    psolid(sh, (0, 0, 128, 128), (214, 170, 40), rng, 0.1, 14)
    pstreaks(sh, (0, 0, 128, 128), rng, 0.3)
    S = (0, 0, 128, 128)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    boxall(base, -3.0, 3.0, 0, 0.9, -3.0, 3.0, R["dark"], ("ny",))
    for sx in (-1, 1):
        boxall(base, sx * 2.0 - 0.8, sx * 2.0 + 0.8, 0.9, 1.9, -2.6, 2.6, R["conc"], ("ny",))
    ys = [0.9 + 4.0 * i for i in range(9)]
    rs = [0.9 * 1.4142] * 9
    lattice(shaft, ys, rs, S, leg_r=0.08, br_r=0.04, x_brace=False)
    y0 = ys[-1]
    cyl(top, (0, y0, 0), (0, y0 + 0.5, 0), 1.2, 12, R["dark"], (False, True))
    box(top, -0.7, 0.7, y0 + 0.5, y0 + 2.5, 0.8, 2.2, {k: R["cab"] for k in ("pz", "nz", "px", "nx", "py")})
    box(top, -0.45, 0.45, y0 + 1.2, y0 + 2.2, 2.2, 2.22, {"pz": R["glass"]})
    jl, cj = 24.0, 8.0
    yj = y0 + 3.2
    for sx in (-0.55, 0.55):
        cyl(top, (sx, yj + 0.7, 0.5), (sx * 0.2, yj, jl), 0.07, 4, R["yel"], (False, False))
        cyl(top, (sx, yj + 0.7, 0.5), (sx, yj + 0.7, -cj), 0.07, 4, R["yel"], (False, False))
    cyl(top, (0, yj - 0.3, 0.5), (0, yj - 0.15, jl), 0.07, 4, R["yel"], (False, False))
    for zz in np.linspace(0.5, jl, 9):
        cyl(top, (-0.55, yj + 0.7, zz), (0, yj - 0.3, zz), 0.035, 4, R["yel"], (False, False))
        cyl(top, (0.55, yj + 0.7, zz), (0, yj - 0.3, zz), 0.035, 4, R["yel"], (False, False))
    boxall(top, -0.7, 0.7, yj - 0.2, yj + 0.5, -cj, -cj + 1.0, R["conc"])
    boxall(top, -0.7, 0.7, yj - 0.2, yj + 0.5, -cj + 1.0, -cj + 2.0, R["conc"])
    cyl(top, (0, y0 + 0.5, 0), (0, y0 + 7.0, 0.5), 0.05, 4, R["yel"], (False, False))
    cyl(top, (0, y0 + 7.0, 0.5), (0, yj + 0.7, 0.5), 0.1, 4, R["yel"], (False, False))
    cyl(top, (0, y0 + 5.0, -1.0), (0, yj + 0.7, -cj + 0.5), 0.03, 4, R["dark"], (False, False))
    cyl(top, (0, y0 + 5.0, -1.0), (0, yj + 0.7, jl - 0.5), 0.03, 4, R["dark"], (False, False))
    boxall(top, -0.25, 0.25, yj - 0.5, yj - 0.3, 14.0, 14.7, R["dark"])
    cyl(top, (0, yj - 0.5, 14.35), (0, yj - 7.0, 14.35), 0.02, 4, R["dark"], (False, False))
    boxall(top, -0.2, 0.2, yj - 7.5, yj - 7.0, 14.15, 14.55, R["dark"])
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 4.0


def model_street_lamp():
    rng = np.random.default_rng(34)
    a = tex(128, 128, (70, 74, 78))
    R = dict(steel=(0, 0, 64, 64), lamp=(64, 0, 64, 32), glass=(64, 32, 64, 32), conc=(0, 64, 64, 64))
    psolid(a, R["steel"], (74, 80, 84), rng, 0.1, 8)
    psolid(a, R["lamp"], (96, 100, 104), rng, 0.08, 8)
    psolid(a, R["glass"], (246, 232, 170), rng, 0.05, 8)
    conc(a, R["conc"], rng, (130, 126, 118))
    sh = tex(64, 64, (74, 80, 84))
    psolid(sh, (0, 0, 64, 64), (74, 80, 84), rng, 0.1, 8)
    sh[:, 20:24] *= 1.3
    base, shaft, top = Mesh(), Mesh(), Mesh()
    cyl(base, (0, 0, 0), (0, 0.5, 0), 0.22, 12, R["conc"], (False, True))
    cyl(base, (0, 0.5, 0), (0, 0.9, 0), 0.12, 12, R["steel"], (False, False), 0.09)
    box(base, -0.1, 0.1, 0.2, 0.9, 0.09, 0.14, {"pz": R["lamp"]})
    y0, y1 = 0.9, 8.0
    cyl(shaft, (0, y0, 0), (0, y1, 0), 0.085, 8, (0, 0, 64, 64), (False, False), 0.055)
    cyl(top, (0, y1, 0), (0, y1 + 0.5, 0), 0.055, 8, R["steel"], (False, False), 0.045)
    cyl(top, (0, y1 + 0.5, 0), (0, y1 + 0.7, 0.3), 0.045, 8, R["steel"], (False, False))
    cyl(top, (0, y1 + 0.7, 0.3), (0, y1 + 0.7, 1.7), 0.045, 8, R["steel"], (False, False))
    box(top, -0.17, 0.17, y1 + 0.55, y1 + 0.75, 1.5, 2.3, {"pz": R["lamp"], "nz": R["lamp"], "px": R["lamp"], "nx": R["lamp"], "py": R["lamp"]})
    box(top, -0.13, 0.13, y1 + 0.52, y1 + 0.55, 1.55, 2.25, {"ny": R["glass"]})
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 4.0


def model_power_pole():
    rng = np.random.default_rng(35)
    a = tex(128, 128, (100, 80, 56))
    R = dict(wood=(0, 0, 64, 64), ins=(64, 0, 64, 64), conc=(0, 64, 64, 64))
    psolid(a, R["wood"], (104, 82, 58), rng, 0.15, 8)
    psolid(a, R["ins"], (116, 70, 48), rng, 0.15, 8)
    conc(a, R["conc"], rng, (140, 136, 128))
    sh = tex(64, 128, (104, 82, 58))
    psolid(sh, (0, 0, 64, 128), (104, 82, 58), rng, 0.18, 10)
    for gy in range(0, 128, 3):
        sh[gy, :] *= 0.9
    pstreaks(sh, (0, 0, 64, 128), rng, 0.35)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    cyl(base, (0, 0, 0), (0, 0.4, 0), 0.28, 8, R["conc"], (False, True))
    y0, y1 = 0.4, 9.5
    cyl(shaft, (0, y0, 0), (0, y1, 0), 0.16, 8, (0, 0, 64, 128), (False, False), 0.1)
    box(top, -1.1, 1.1, y1 - 0.5, y1 - 0.38, -0.06, 0.06, {k: R["wood"] for k in ("pz", "nz", "px", "nx", "py", "ny")})
    box(top, -0.8, 0.8, y1 - 1.3, y1 - 1.18, -0.06, 0.06, {k: R["wood"] for k in ("pz", "nz", "px", "nx", "py", "ny")})
    for sx in (-1.0, 0.0, 1.0):
        insulator(top, sx, y1 - 0.38, 0, 0.45, R["ins"])
    cyl(top, (0, y1, 0), (0, y1 + 0.3, 0), 0.1, 8, R["wood"], (False, True), 0.06)
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 3.0


def model_water_tower():
    rng = np.random.default_rng(36)
    a = tex(256, 256, (150, 146, 136))
    R = dict(found=(0, 0, 128, 48), tank=(0, 48, 128, 96), roof=(128, 0, 128, 64), steel=(128, 64, 128, 32), under=(128, 96, 128, 64), rail=(0, 144, 64, 32), plat=(64, 144, 64, 32))
    conc(a, R["found"], rng, (120, 116, 108))
    grime_bottom(a, R["found"], 0.4)
    psolid(a, R["tank"], (190, 186, 176), rng, 0.1, 20)
    for xx in range(0, 128, 16):
        a[48:144, xx] *= 0.82
    for yy in (0, 31, 63):
        a[48 + yy : 50 + yy, 0:128] *= 0.7
    pstreaks(a, R["tank"], rng, 0.35)
    solid(a, R["roof"], (96, 100, 104), rng, 0.12, 14)
    for sx in range(0, 128, 16):
        a[0:64, 128 + sx] *= 0.7
    steel(a, R["steel"], rng, (70, 76, 80))
    conc(a, R["under"], rng, (130, 126, 118))
    solid(a, R["rail"], (200, 170, 40), rng, 0.08, 8)
    solid(a, R["plat"], (60, 62, 64), rng, 0.08, 6)
    sh = tex(256, 64, (150, 146, 136))
    PAN, LAD = (0, 0, 192, 64), (192, 0, 64, 64)
    psolid(sh, PAN, (160, 156, 144), rng, 0.14, 26)
    for sx in range(0, 192, 16):
        sh[:, sx] *= 0.74
    pstreaks(sh, PAN, rng, 0.35)
    sh[0:2, :192] *= 0.7
    sh[62:64, :192] *= 0.7
    ladder_tex(sh, LAD, 11)
    base, shaft, top = Mesh(), Mesh(), Mesh()
    n, rot = 16, PI / 16
    ring(base, 0, 0, 2.6, 2.6, 0, 0.8, n, R["found"], rot, urep=2)
    ring_flat(base, 0, 0, 2.0, 2.6, 0.8, n, R["found"], True, rot)
    y0, y1, tile, rs = 0.8, 18.0, 3.4, 2.0
    ring(shaft, 0, 0, rs, rs, y0, y1, n, PAN, rot, urep=2, v0=0.0, v1=vr(y1, y0, tile))
    ap = rs * np.cos(PI / n)
    vt = vr(y1, y0, tile)
    Q(shaft, [(-0.25, y0, ap + 0.2), (0.25, y0, ap + 0.2), (0.25, y1, ap + 0.2), (-0.25, y1, ap + 0.2)], LAD, (0, 0, 1), 0, 1, 0, vt)
    Q(shaft, [(0.25, y0, ap + 0.2), (0.25, y0, ap - 0.05), (0.25, y1, ap - 0.05), (0.25, y1, ap + 0.2)], LAD, (1, 0, 0), 0, 0.2, 0, vt)
    Q(shaft, [(-0.25, y0, ap - 0.05), (-0.25, y0, ap + 0.2), (-0.25, y1, ap + 0.2), (-0.25, y1, ap - 0.05)], LAD, (-1, 0, 0), 0, 0.2, 0, vt)
    ring(top, 0, 0, 2.0, 4.6, y1, y1 + 1.6, n, R["under"], rot, urep=2, smooth=False)
    ring_flat(top, 0, 0, 4.6, 5.1, y1 + 1.6, n, R["plat"], True, rot)
    ring_flat(top, 0, 0, 4.6, 5.1, y1 + 1.55, n, R["plat"], False, rot)
    ring(top, 0, 0, 4.6, 4.6, y1 + 1.6, y1 + 5.6, n, R["tank"], rot, urep=2)
    ring(top, 0, 0, 4.7, 4.7, y1 + 5.4, y1 + 5.7, n, R["steel"], rot, urep=2)
    ring_flat(top, 0, 0, 4.6, 4.7, y1 + 5.7, n, R["steel"], True, rot)
    ring(top, 0, 0, 4.6, 1.2, y1 + 5.7, y1 + 7.5, n, R["roof"], rot, urep=2, smooth=False)
    cyl(top, (0, y1 + 7.5, 0), (0, y1 + 8.1, 0), 0.5, 12, R["steel"], (False, True))
    cyl(top, (0, y1 + 8.1, 0), (0, y1 + 9.3, 0), 0.04, 4, R["steel"], (False, True))
    for k in range(16):
        ang = rot + 2 * PI * k / 16
        px, pz = 5.0 * np.sin(ang), 5.0 * np.cos(ang)
        boxall(top, px - 0.04, px + 0.04, y1 + 1.6, y1 + 2.6, pz - 0.04, pz + 0.04, R["rail"], ("ny",))
    ring(top, 0, 0, 5.05, 5.05, y1 + 2.5, y1 + 2.57, n, R["rail"], rot, urep=2)
    ring(top, 0, 0, 4.98, 4.98, y1 + 2.5, y1 + 2.57, n, R["rail"], rot, urep=2, inward=True)
    ring_flat(top, 0, 0, 4.98, 5.05, y1 + 2.57, n, R["rail"], True, rot)
    return {"base": (base, "atlas"), "shaft": (shaft, "shaft"), "top": (top, "atlas")}, {"atlas": a, "shaft": sh}, 3.4


def model_transformer():
    rng = np.random.default_rng(37)
    a = tex(256, 256, (150, 146, 136))
    R = dict(wall=(0, 0, 128, 96), side=(128, 0, 128, 96), door=(0, 96, 128, 96), roof=(128, 96, 64, 64), ins=(192, 96, 64, 64), plinth=(128, 160, 128, 32))
    conc(a, R["wall"], rng, (156, 152, 142), seams=[0])
    conc(a, R["side"], rng, (156, 152, 142), seams=[0])
    pstreaks(a, R["wall"], rng, 0.2)
    solid(a, R["door"], (170, 172, 168), rng, 0.08, 14)
    for dx in (0, 64):
        a[104:184, dx + 6 : dx + 58] *= 0.88
        for yy in range(112, 176, 6):
            a[yy : yy + 2, dx + 10 : dx + 54] *= 0.7
    a[96:192, 62:66] = (40, 40, 40)
    a[130:140, 20:44] = (230, 200, 40)
    a[132:138, 28:36] = (30, 30, 30)
    conc(a, R["roof"], rng, (110, 108, 102))
    psolid(a, R["ins"], (116, 70, 48), rng, 0.15, 8)
    solid(a, R["plinth"], (96, 94, 88), rng, 0.1, 10)
    m = Mesh()
    w, d, h = 1.7, 1.2, 3.2
    box(m, -w, w, 0.3, h, -d, d, {"pz": R["door"], "nz": R["wall"], "px": R["side"], "nx": R["side"]})
    box(m, -w - 0.08, w + 0.08, 0.0, 0.3, -d - 0.08, d + 0.08, {"pz": R["plinth"], "nz": R["plinth"], "px": R["plinth"], "nx": R["plinth"], "py": R["plinth"]})
    box(m, -w - 0.12, w + 0.12, h, h + 0.15, -d - 0.12, d + 0.12, {"pz": R["roof"], "nz": R["roof"], "px": R["roof"], "nx": R["roof"], "py": R["roof"], "ny": R["roof"]})
    for sx in (-0.9, 0.0, 0.9):
        insulator(m, sx, h + 0.15 + 0.75, 0.0, 0.7, R["ins"])
        cyl(m, (sx, h + 0.15, 0), (sx, h + 0.9, 0), 0.07, 6, R["ins"], (False, False))
    return {"main": (m, "atlas")}, {"atlas": a}, 0.0


POINTS = {
    "c_power_tower": model_power_tower,
    "c_mast": model_mast,
    "c_crane": model_crane,
    "c_street_lamp": model_street_lamp,
    "c_power_pole": model_power_pole,
    "c_water_tower": model_water_tower,
    "c_transformer": model_transformer,
}

PARTS = {
    "c_roof_chimney": part_chimney_stack,
    "c_roof_vent": part_vent,
    "c_roof_dormer": part_dormer,
    "c_roof_skylight": part_skylight,
    "c_roof_ac": part_ac,
    "c_roof_antenna": part_antenna,
}
MODELS = {"c_chimney": model_chimney, "c_silo": model_silo, "c_tank": model_tank}


def main():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    what = argv or ["models", "facades", "roofs", "parts"]
    os.makedirs(TEXSRC, exist_ok=True)
    os.makedirs(TILING_DIR, exist_ok=True)
    points = []
    if "models" in what or "points" in what:
        allm = dict(MODELS)
        allm.update(POINTS)
        for name, fn in allm.items():
            if "points" in what and "models" not in what and name in MODELS:
                continue
            parts, images, tile = fn()
            dims, tris = export_model(name, parts, images)
            points.append((name, dims[1], max(dims[0], dims[2]), tile))
        with open(os.path.join(MODEL_DIR, "points.txt"), "a" if ("points" in what and "models" not in what) else "w", encoding="utf8") as f:
            if not ("points" in what and "models" not in what):
                f.write("# nazwa ref_wysokosc_m ref_srednica_m czesc_skalowana min_skala_wys max_skala_wys tile_v_m (czesc - = bez skalowania wysokosci)\n")
            for n, h, d, t in points:
                if t:
                    f.write("%s %.2f %.2f shaft 0.5 2.0 %s\n" % (n, h, d, t))
                else:
                    f.write("%s %.2f %.2f - 1.0 1.0 0\n" % (n, h, d))
    if "facades" in what:
        with open(os.path.join(TILING_DIR, "facades.txt"), "w", encoding="utf8") as f:
            f.write("# klasa plik kolumny wiersze komorka_szer_m komorka_wys_m\n")
            for cls in CLASSES:
                write_png(os.path.join(TEXSRC, "c_facade_%s.png" % cls), finish(make_facade(cls)))
                f.write("%s c_facade_%s 4 3 4 3\n" % (cls, cls))
    if "roofs" in what:
        with open(os.path.join(TILING_DIR, "roofs.txt"), "w", encoding="utf8") as f:
            f.write("# rodzaj plik (tekstura 256x256 = 4x4 m, powtarzalna)\n")
            for r in ROOFS:
                write_png(os.path.join(TEXSRC, "c_roof_%s.png" % r), finish(make_roof(r)))
                f.write("%s c_roof_%s\n" % (r, r))
    if "parts" in what:
        for name, fn in PARTS.items():
            mesh, atlas, size = fn()
            export_model(name, {"main": (mesh, "atlas")}, {"atlas": atlas})


if __name__ == "__main__":
    main()
