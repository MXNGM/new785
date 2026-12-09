"""The C++ station generator (stationgen, te::osm) against tools/station_gen.py on the same OSM data.

Needs a built stationgen: set STATIONGEN=<path> or build to build/windows/bin/*/stationgen.exe
(Linux check build: /tmp/lc/bin/stationgen). Skipped when it is missing.
Record order and segment numbering may differ (graph walk order), so geometry is compared as sets:
segments by their end points (either direction), every other record by its points, within 5 cm.
Props differ on purpose (other random generator); tree variants too, positions must match.
"""

import glob
import math
import os
import subprocess
import sys
import tempfile
import unittest
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import station_gen  # noqa: E402

STATIONS = ["bedzin", "dabrowa_gornicza", "wroclaw_glowny", "majdan_krolewski", "lowicz_przedmiescie"]
TOL = 0.05


def find_exe():
    env = os.environ.get("STATIONGEN")
    if env and os.path.exists(env):
        return env
    for pat in ("build/windows/bin/*/stationgen.exe", "build/*/bin/stationgen", "/tmp/lc/bin/stationgen"):
        hits = sorted(glob.glob(pat if os.path.isabs(pat) else os.path.join(ROOT, pat)))
        if hits:
            return hits[0]
    return None


def records(path):
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            kind, *rest = line.split()
            out.setdefault(kind, []).append(rest)
    return out


def nums(rest, skip=0):
    return [float(v) for v in rest[skip:]]


def close(a, b):
    return len(a) == len(b) and all(abs(x - y) <= TOL for x, y in zip(a, b))


def unmatched(a_list, b_list, key=lambda v: v, alt=None):
    """Items of a_list without a counterpart in b_list (each b used once)."""
    buckets = {}
    for i, b in enumerate(b_list):
        kb = key(b)
        buckets.setdefault((round(kb[0] / 5), round(kb[1] / 5)) if kb else None, []).append(i)
    used, missing = set(), []
    for a in a_list:
        ka = key(a)
        found = False
        cands = []
        if ka:
            bx, bz = round(ka[0] / 5), round(ka[1] / 5)
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    cands += buckets.get((bx + dx, bz + dz), [])
        else:
            cands = buckets.get(None, [])
        for i in cands:
            if i in used:
                continue
            b = b_list[i]
            if close(a, b) or (alt and close(alt(a), b)):
                used.add(i)
                found = True
                break
        if not found:
            missing.append(a)
    return missing


def seg_points(rest):
    v = nums(rest)
    return [v[0], v[2], v[3], v[5], v[6], v[8], v[9], v[11]]


def seg_reverse(v):
    return v[6:8] + v[4:6] + v[2:4] + v[0:2]


@unittest.skipUnless(find_exe(), "stationgen not built")
class CppGeneratorMatchesPython(unittest.TestCase):
    def run_both(self, name):
        tmp = tempfile.mkdtemp()
        poly = os.path.join(ROOT, "assets", "osm", name + ".geojson")
        data = [os.path.join(ROOT, "assets", "osm", name + ".json.gz")]
        bar = os.path.join(ROOT, "assets", "osm", name + "_barriers.json.gz")
        if os.path.exists(bar):
            data.append(bar)
        extra = ["--origin", "51.0981461", "17.0371566"] if name == "wroclaw_glowny" else []
        py, cpp = os.path.join(tmp, "py.stn"), os.path.join(tmp, "cpp.stn")
        station_gen.main(["--polygon", poly, "--json", *data, "--out", py, *extra])
        subprocess.run([find_exe(), "--polygon", poly, "--json", *data, "--out", cpp, *extra], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return records(py), records(cpp)

    def check(self, name):
        py, cpp = self.run_both(name)
        for kind in sorted(set(py) | set(cpp)):
            a, b = py.get(kind, []), cpp.get(kind, [])
            if kind not in ("tree", "prop"):
                self.assertEqual(len(a), len(b), f"{name}: count of '{kind}'")
        self.assertEqual(Counter(r[1] for r in py.get("t", [])), Counter(r[1] for r in cpp.get("t", [])), name)
        self.assertEqual(Counter(r[1] for r in py.get("c", [])), Counter(r[1] for r in cpp.get("c", [])), name)
        segs_py = [seg_points(r) for r in py["s"]]
        segs_cpp = [seg_points(r) for r in cpp["s"]]
        self.assertEqual(unmatched(segs_py, segs_cpp, key=lambda v: v[:2], alt=seg_reverse), [], f"{name}: segments")
        for kind, skip in (("p", 0), ("road", 1), ("bld", 1), ("house", 2), ("veg", 1), ("fence", 1), ("ground", 0)):
            a = [[float(x) for x in r[:skip]] + nums(r, skip) for r in py.get(kind, [])]
            b = [[float(x) for x in r[:skip]] + nums(r, skip) for r in cpp.get(kind, [])]
            miss = unmatched(a, b, key=lambda v, s=skip: v[s:s + 2])
            self.assertLessEqual(len(miss), max(0, len(a) // 200), f"{name}: '{kind}' records without a match: {miss[:3]}")
        trees_py = sorted((round(float(x), 1), round(float(z), 1)) for r in py.get("tree", []) for x, z in zip(r[1::2], r[2::2]))
        trees_cpp = sorted((round(float(x), 1), round(float(z), 1)) for r in cpp.get("tree", []) for x, z in zip(r[1::2], r[2::2]))
        self.assertEqual(len(trees_py), len(trees_cpp), f"{name}: trees")
        self.assertTrue(all(math.dist(p, q) < 0.2 for p, q in zip(trees_py, trees_cpp)), f"{name}: tree positions")

    def test_stations(self):
        for name in STATIONS:
            with self.subTest(station=name):
                self.check(name)


if __name__ == "__main__":
    unittest.main()
