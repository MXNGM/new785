"""Pojazd MaSzyny (.e3d) -> wersja w stylu PS1/PS2 (mniej trójkątów, małe tekstury z paletą, bez normalmap).
Wynik to folder w formacie MaSzyny do importu przez 785 (--import-e3d / launcher).

python -I tools/ps2_vehicle/ps2_vehicle.py I:/MaSZyna/dynamic/pkp/sm42_v1/6d.e3d C:/Users/hamax/Desktop/QC/sm42_6d_ps2
"""
import argparse
import os
import re
import shutil
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "blender"))
import io_import_e3d as E
from ps2_e3d import convert


def args():
    p = argparse.ArgumentParser()
    p.add_argument("e3d")
    p.add_argument("out")
    p.add_argument("--root", default="", help="katalog główny MaSzyny (domyślnie szukany w górę)")
    p.add_argument("--ext", default="0.15,0.07", help="nadwozie: udział trójkątów, tolerancja [m]")
    p.add_argument("--cab", default="0.25,0.015", help="kabina")
    p.add_argument("--int", default="0.2,0.03", help="wnętrze low-poly")
    p.add_argument("--keep-size", type=float, default=3.0, help="duże rzadkie części [m] bez upraszczania (rama, budka)")
    p.add_argument("--skin-size", type=int, default=512)
    p.add_argument("--skin-colors", type=int, default=0, help="0 = pełny kolor")
    p.add_argument("--tex-size", type=int, default=128)
    p.add_argument("--tex-big", type=int, default=256, help="dla tekstur >= 1024 px")
    p.add_argument("--tex-colors", type=int, default=256)
    return p.parse_args()


class Policy:
    def __init__(self, spec, keep):
        self.ratio, self.tol = (float(x) for x in spec.split(","))
        self.keep = keep

    def __call__(self, s, n, size):
        if n < 40 or (size > self.keep and n / size < 50) or self.ratio >= 1.0:
            return 1.0, 0.0
        return self.ratio, self.tol


def policy(spec, keep):
    return Policy(spec, keep)


def pow2_floor(x):
    p = 1
    while p * 2 <= x:
        p *= 2
    return p


def dds_rgba(img, path):
    w, h = img.size
    mips = [img]
    while w > 1 or h > 1:
        w, h = max(1, w // 2), max(1, h // 2)
        mips.append(mips[-1].resize((w, h), Image.BOX))
    hdr = bytearray(124)
    struct.pack_into("<7I", hdr, 0, 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x8, img.size[1], img.size[0],
                     img.size[0] * 4, 0, len(mips))
    struct.pack_into("<2I4s", hdr, 72, 32, 0x4, b"DX10")
    struct.pack_into("<I", hdr, 104, 0x1000 | 0x8 | 0x400000)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"DDS " + hdr + struct.pack("<5I", 29, 3, 0, 1, 0))
        for m in mips:
            f.write(m.convert("RGBA").tobytes())


def ps2_texture(src, dst, max_side, colors):
    im = Image.open(src)
    im.load()
    if not src.lower().endswith(".dds"):
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    im = im.convert("RGBA")
    w, h = im.size
    tw = min(pow2_floor(w), max_side)
    th = pow2_floor(max(1, round(h * tw / w)))
    small = im.resize((tw, th), Image.LANCZOS, reducing_gap=3.0)
    a = np.asarray(small.getchannel("A"))
    rgb = small.convert("RGB")
    if colors:
        rgb = rgb.quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    if a.min() < 250:
        a = (np.round(a / 255.0 * 15) * 17).astype(np.uint8)
    out = rgb.convert("RGBA")
    out.putalpha(Image.fromarray(a))
    dds_rgba(out, dst)
    return (w, h), out.size


def texture_names(e3d):
    return [t for t in E.parse_e3d(open(e3d, "rb").read())["textures"] if t and t.lower() != "colored"]


def mmd_value(mmd, key):
    if not os.path.isfile(mmd):
        return ""
    toks = open(mmd, "rb").read().decode("cp1250", "replace").split()
    for i in range(len(toks) - 1):
        if toks[i].lower() == key + ":":
            return toks[i + 1]
    return ""


def main():
    a = args()
    e3d = os.path.abspath(a.e3d)
    src = os.path.dirname(e3d)
    stem = os.path.splitext(os.path.basename(e3d))[0]
    root = a.root or E.find_maszyna_root(e3d)
    out = a.out
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    mmd = os.path.join(src, stem + ".mmd")
    models = [(os.path.basename(e3d), policy(a.ext, a.keep_size))]
    for key, spec in (("lowpolyinterior", a.int), ("cab1model", a.cab)):
        v = mmd_value(mmd, key)
        if v and v.lower() != "none":
            models.append((os.path.splitext(v)[0] + ".e3d", policy(spec, a.keep_size)))
    report, names = [], set()
    pool = ProcessPoolExecutor(max_workers=max(1, (os.cpu_count() or 2) - 1))
    jobs = []
    for name, pol in models:
        path = os.path.join(src, name)
        if not os.path.isfile(path):
            report.append(f"brak modelu: {name}")
            continue
        jobs.append((name, pool.submit(convert, path, os.path.join(out, name), pol)))
        names.update(texture_names(path))
    comp = os.path.join(src, "components")
    if os.path.isdir(comp):
        os.makedirs(os.path.join(out, "components"))
        for c in os.listdir(comp):
            if c.lower().endswith(".e3d"):
                shutil.copy2(os.path.join(comp, c), os.path.join(out, "components", c))
                names.update(texture_names(os.path.join(comp, c)))

    for f in os.listdir(src):
        fl = f.lower()
        if fl.endswith(".inc") or (fl.startswith(stem.lower() + ".") and fl.endswith((".mmd", ".fiz", ".inc"))):
            shutil.copy2(os.path.join(src, f), os.path.join(out, f))

    tjobs = []
    for n in sorted(names):
        d, _ = E.resolve_material(n, src, root)
        if not d:
            report.append(f"brak tekstury: {n}")
            continue
        n2 = n.replace("\\", "/").lstrip("/")
        st = n2[:-4] if n2.lower().endswith((".dds", ".tga", ".png")) else n2
        side = a.tex_big if max(Image.open(d).size) >= 1024 else a.tex_size
        tjobs.append((f"tekstura {n}", pool.submit(ps2_texture, d, os.path.join(out, st + ".dds"), side, a.tex_colors)))

    tex0 = {os.path.basename(t).lower() for t in names}
    os.makedirs(os.path.join(out, "skins"))
    cands = {}
    if os.path.isdir(os.path.join(src, "skins")):
        for f in os.listdir(os.path.join(src, "skins")):
            st, ext = os.path.splitext(f)
            if ext.lower() == ".dds" and not st.lower().endswith(("_normal", "_summer", "_winter", "_autumn", "_spring")):
                cands.setdefault(st.lower(), (st, os.path.join(src, "skins", f)))
    for f in sorted(os.listdir(src)):
        st, ext = os.path.splitext(f)
        if ext.lower() != ".mat" or "," in st or st.lower() in tex0 or st.lower() in cands or st.lower().endswith("_normal"):
            continue
        dif = E.parse_mat(os.path.join(src, f))["diffuse"]
        s = E._find_ref(dif, src, src, root) if dif else ""
        if s:
            cands[st.lower()] = (st, s)
        else:
            report.append(f"brak skorki: {st}")
    for st, s in sorted(cands.values()):
        rel = "skins/" + st
        tjobs.append((f"skorka {st}", pool.submit(ps2_texture, s, os.path.join(out, rel + ".dds"), a.skin_size, a.skin_colors)))
        with open(os.path.join(out, st + ".mat"), "w", encoding="cp1250", newline="\r\n") as m:
            m.write(f"texture1: {rel}\n")

    snd = set()
    for f in os.listdir(out):
        if f.lower().endswith((".mmd", ".inc")):
            text = open(os.path.join(out, f), "rb").read().decode("cp1250", "replace")
            for tok in re.split(r"[\s{}\",]+", text):
                if tok.lower().endswith((".wav", ".ogg")):
                    snd.add(os.path.splitext(os.path.basename(tok.replace("\\", "/")))[0].lower())
    index = {}
    for dirs in (src, os.path.join(root, "sounds") if root else ""):
        if not dirs:
            continue
        for dp, _, fs in os.walk(dirs):
            for f in fs:
                s, ext = os.path.splitext(f)
                if ext.lower() in (".wav", ".ogg"):
                    index.setdefault(s.lower(), os.path.join(dp, f))
    os.makedirs(os.path.join(out, "sounds"))
    found = 0
    for s in sorted(snd):
        p = index.get(s)
        if p:
            shutil.copy2(p, os.path.join(out, "sounds", os.path.basename(p)))
            found += 1
        else:
            report.append(f"brak dzwieku: {s}")
    report.append(f"dzwieki: {found}/{len(snd)}")
    head = []
    for name, j in jobs:
        b, n, nv = j.result()
        head.append(f"{name}: {b} -> {n} trojkatow, {nv} wierzcholkow")
    for label, j in tjobs:
        s0, s1 = j.result()
        report.append(f"{label}: {s0[0]}x{s0[1]} -> {s1[0]}x{s1[1]}")
    pool.shutdown()
    report = head + report
    open(os.path.join(out, "PS2_raport.txt"), "w", encoding="utf-8").write("\n".join(report) + "\n")
    print("\n".join(r for r in report if not r.startswith(("tekstura", "skorka"))))


if __name__ == "__main__":
    main()
