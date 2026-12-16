import io
import math
import os
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "..", "Tools"))
import station_gen  # noqa: E402

DATA = os.path.join(ROOT, "tests", "data", "osm")
FIXTURE = os.path.join(DATA, "synthetic_station.json")
POLYGON = os.path.join(DATA, "synthetic_station.geojson")


def parse_stn(text):
    st = {"s": [], "j": [], "w": [], "b": [], "t": [], "c": [], "p": [], "ground": [], "road": [],
          "bld": [], "tree": [], "start": None, "station": None, "origin": None}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        k, *v = line.split()
        if k == "s":
            f = list(map(float, v))
            if len(f) == 12:
                assert all(abs(f[i] - 0.45) < 1e-6 for i in range(1, 12, 3))
                f = [c for i, c in enumerate(f) if i % 3 != 1]
            assert len(f) == 8
            st["s"].append([(f[i], f[i + 1]) for i in range(0, 8, 2)])
        elif k == "j":
            a, b, c, d = map(int, v)
            st["j"].append(((a, b), (c, d)))
        elif k == "w":
            n = list(map(int, v))
            st["w"].append((n[0], [(n[1], n[2]), (n[3], n[4]), (n[5], n[6])]))
        elif k == "b":
            st["b"].append(tuple(map(int, v)))
        elif k == "t":
            st["t"].append((int(v[0]), v[1]))
        elif k == "c":
            n = int(v[0])
            ends = [(int(v[2 + 2 * i]), int(v[3 + 2 * i])) for i in range(n)]
            assert len(v) == 2 + 2 * n
            st["c"].append((v[1], ends))
        elif k == "p":
            st["p"].append(list(map(float, v)))
        elif k == "ground":
            f = list(map(float, v))
            st["ground"].append([(f[i], f[i + 1]) for i in range(0, len(f), 2)])
        elif k in ("road", "bld", "tree"):
            f = list(map(float, v[1:]))
            assert len(f) % 2 == 0
            st[k].append((float(v[0]), [(f[i], f[i + 1]) for i in range(0, len(f), 2)]))
        elif k == "wire":
            f = list(map(float, v[1:]))
            assert len(f) % 2 == 0 and len(f) >= 4
            st.setdefault("wire", []).append((float(v[0]), [(f[i], f[i + 1]) for i in range(0, len(f), 2)]))
        elif k == "veg":
            f = list(map(float, v[1:]))
            assert len(f) % 2 == 0 and len(f) >= 6
            st.setdefault("veg", []).append((float(v[0]), [(f[i], f[i + 1]) for i in range(0, len(f), 2)]))
        elif k in ("house", "fence"):
            f = list(map(float, v[2:] if k == "house" else v[1:]))
            assert len(f) % 2 == 0
            st.setdefault(k, []).append((float(v[0]), [(f[i], f[i + 1]) for i in range(0, len(f), 2)]))
        elif k == "prop":
            st.setdefault("prop", []).append((v[0], float(v[1]), float(v[2]), float(v[3])))
        elif k == "start":
            st["start"] = (int(v[0]), float(v[1]), int(v[2]))
        elif k in ("station", "origin"):
            st[k] = v
        else:
            raise ValueError("unknown record " + k)
    return st


def bez(c, t):
    u = 1 - t
    return tuple(u ** 3 * c[0][i] + 3 * u * u * t * c[1][i] + 3 * u * t * t * c[2][i] + t ** 3 * c[3][i] for i in (0, 1))


def end_dir(c, end):
    """Unit tangent pointing out of the segment at `end`."""
    d = (c[0][0] - c[1][0], c[0][1] - c[1][1]) if end == 0 else (c[3][0] - c[2][0], c[3][1] - c[2][1])
    l = math.hypot(*d)
    return (d[0] / l, d[1] / l)


def generate(out):
    with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
        station_gen.main(["--polygon", POLYGON, "--json", FIXTURE, "--out", out])
    with open(out, encoding="utf-8") as f:
        return f.read()


class StationGenTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.text = generate(os.path.join(cls.tmp.name, "a.stn"))
        cls.st = parse_stn(cls.text)
        cls.samples = []
        for c in cls.st["s"]:
            cls.samples += [bez(c, i / 100) for i in range(101)]

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def track_dist(self, p):
        return min(math.dist(p, q) for q in self.samples)

    def test_parses(self):
        st = self.st
        self.assertEqual(st["station"], ["Bedzin_Test"])
        self.assertGreater(len(st["s"]), 50)
        self.assertEqual(sorted(n for n, _ in st["w"]), [1, 2, 5, 6, 7, 8, 9, 10])
        self.assertEqual(len(st["b"]), 1)
        self.assertEqual(len(st["ground"]), 1)
        self.assertEqual(len(st["ground"][0]), 5)
        self.assertGreater(len(st["p"]), 0)
        self.assertGreater(len(st["road"]), 0)
        self.assertGreater(len(st["tree"]), 0)
        densities = [d for d, _ in st["veg"]]
        self.assertEqual(densities[0], station_gen.ZONE_OPEN)
        self.assertGreaterEqual(densities.count(station_gen.ZONE_FOREST), 3)
        self.assertGreaterEqual(densities.count(0.0), len(st["c"]))
        self.assertIsNotNone(st["start"])
        for _, pts in st["tree"]:
            self.assertLessEqual(len(pts), station_gen.TREES_PER_LINE)
        n = len(st["s"])
        for a, b in st["j"]:
            self.assertTrue(0 <= a[0] < n and 0 <= b[0] < n)

    def test_narrow_gauge_skipped(self):
        for c in self.st["s"]:
            for p in c:
                self.assertFalse(-320 < p[0] < -180 and 135 < p[1] < 160, p)

    def test_connectors(self):
        st = self.st
        self.assertEqual(sorted((name, len(ends)) for name, ends in st["c"]),
                         [("Dabrowa_Gornicza", 2), ("S", 1), ("Sosnowiec_Glowny", 2)])
        used = set()
        for a, b in st["j"]:
            used |= {a, b}
        for _, ends in st["w"]:
            used |= set(ends)
        used |= set(st["b"])
        for name, ends in st["c"]:
            dirs, outers, inners = [], [], []
            for seg, end in ends:
                self.assertEqual(end, 1)
                c = st["s"][seg]
                self.assertNotIn((seg, end), used, name)
                self.assertIn((seg, 0), used, name)
                length = math.dist(c[0], c[3])
                self.assertAlmostEqual(length, 50.0, delta=0.01)
                d = ((c[3][0] - c[0][0]) / length, (c[3][1] - c[0][1]) / length)
                for p in (c[1], c[2]):
                    off = (p[0] - c[0][0]) * d[1] - (p[1] - c[0][1]) * d[0]
                    self.assertLess(abs(off), 0.005, name)
                dirs.append(d)
                outers.append(c[3])
                inners.append(c[0])
            if len(ends) == 2:
                self.assertGreater(dirs[0][0] * dirs[1][0] + dirs[0][1] * dirs[1][1], math.cos(math.radians(0.05)))
                self.assertAlmostEqual(math.dist(outers[0], outers[1]), 4.0, delta=0.01)
                self.assertAlmostEqual(math.dist(inners[0], inners[1]), 4.0, delta=0.01)
                d = dirs[0]
                left = (d[1], -d[0])
                v = (outers[0][0] - outers[1][0], outers[0][1] - outers[1][1])
                self.assertGreater(v[0] * left[0] + v[1] * left[1], 3.9, name)

    def test_g1_joints(self):
        st = self.st
        for a, b in st["j"]:
            ca, cb = st["s"][a[0]], st["s"][b[0]]
            pa = ca[3] if a[1] else ca[0]
            pb = cb[3] if b[1] else cb[0]
            self.assertLess(math.dist(pa, pb), 0.01, (a, b))
            ta, tb = end_dir(ca, a[1]), end_dir(cb, b[1])
            cos = -(ta[0] * tb[0] + ta[1] * tb[1])
            self.assertGreater(cos, math.cos(math.radians(1.0)), (a, b))

    def test_trees_clear_of_tracks(self):
        st = self.st
        cells = {}
        for q in self.samples:
            cells.setdefault((int(q[0] // 10), int(q[1] // 10)), []).append(q)
        count = 0
        for _, pts in st["tree"]:
            for p in pts:
                count += 1
                cx, cz = int(p[0] // 10), int(p[1] // 10)
                near = [q for dx in (-1, 0, 1) for dz in (-1, 0, 1) for q in cells.get((cx + dx, cz + dz), [])]
                if near:
                    self.assertGreaterEqual(min(math.dist(p, q) for q in near), 5.95, p)
                self.assertTrue(station_gen.point_in_ring(p, st["ground"][0]), p)
        self.assertGreater(count, 0)

    def test_connector_strips_are_clearings(self):
        st = self.st
        clearings = [ring for d, ring in st["veg"] if d == 0.0]
        for _, ends in st["c"]:
            for seg, end in ends:
                c = st["s"][seg]
                p = c[3] if end else c[0]
                inner = c[0] if end else c[3]
                q = (p[0] * 0.8 + inner[0] * 0.2, p[1] * 0.8 + inner[1] * 0.2)
                self.assertTrue(any(station_gen.point_in_ring(q, r) for r in clearings), q)

    def test_connector_strip_empty(self):
        st = self.st
        pieces = []
        for _, ends in st["c"]:
            pad = 13.0 if len(ends) == 2 else 15.0
            for seg, _ in ends:
                c = st["s"][seg]
                pieces.append((c[0], c[3], pad))
        pts = [p for _, ps in st["tree"] for p in ps] + [p for _, ps in st["bld"] for p in ps]
        for p in pts:
            for a, b, pad in pieces:
                self.assertGreater(station_gen.dist_point_seg(p, a, b), pad - 0.05, p)
        for _, ps in st["road"]:
            for u, v in zip(ps, ps[1:]):
                for i in range(21):
                    p = (u[0] + (v[0] - u[0]) * i / 20, u[1] + (v[1] - u[1]) * i / 20)
                    for a, b, pad in pieces:
                        self.assertGreater(station_gen.dist_point_seg(p, a, b), pad - 0.1, p)

    def test_buildings(self):
        st = self.st
        ground = st["ground"][0]
        houses = st.get("house", [])
        self.assertEqual(len(st["bld"]) + len(houses), 6)
        self.assertGreater(len(houses), 0)
        heights = sorted(h for h, _ in st["bld"] + houses)
        self.assertEqual(heights, [7.0, 8.0, 8.0, 8.0, 8.0, 24.0])
        self.assertTrue(all(h <= station_gen.HOUSE_MAX_HEIGHT for h, _ in houses))
        for line in self.text.splitlines():
            if line.startswith("house "):
                self.assertTrue(1.5 <= float(line.split()[2]) <= 5.0, line)
        for _, ring in st["bld"] + houses:
            for p in ring:
                self.assertTrue(station_gen.point_in_ring(p, ground), p)
                self.assertGreater(self.track_dist(p), 3.0)

    def test_roads(self):
        widths = sorted({w for w, _ in self.st["road"]})
        self.assertEqual(widths, [2.0, 3.5, 5.5, 6.5, 7.0])
        ground = self.st["ground"][0]
        for _, pts in self.st["road"]:
            for p in pts:
                self.assertTrue(station_gen.point_in_ring(p, ground) or
                                min(station_gen.dist_point_seg(p, ground[i], ground[(i + 1) % len(ground)])
                                    for i in range(len(ground))) < 0.01, p)

    def test_deterministic(self):
        again = generate(os.path.join(self.tmp.name, "b.stn"))
        self.assertEqual(self.text, again)

    def test_osm_station_cli(self):
        out = os.path.join(self.tmp.name, "osm.stn")
        r = subprocess.run([sys.executable, os.path.join(ROOT, "..", "Tools", "osm_station.py"), "--json", FIXTURE,
                            "--origin", "50.325", "19.13", "--box", "-500", "-200", "500", "200", "--out", out],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(out, encoding="utf-8") as f:
            st = parse_stn(f.read())
        self.assertEqual(len(st["w"]), 8)


if __name__ == "__main__":
    unittest.main()
