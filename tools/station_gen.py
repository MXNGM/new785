"""Station tile generator (M5): OpenStreetMap area -> 785 station file (.stn).

1. Draw the area in tools/station_generator/index.html (open the file in a browser) and save <name>.geojson.
2. python tools/station_gen.py --polygon <name>.geojson --out assets/mods/stations/<name>.stn

Without --json the data comes from Overpass (overpass.private.coffee, fallback overpass-api.de) and the raw
answer is cached in tools/osm_cache/<name>.json (or --cache); later runs reuse it (--refresh fetches again).
--origin lat lon + --box xmin zmin xmax zmax [m] work instead of --polygon, as in osm_station.py.

Writes tracks (gauge 1435 only), switches, track numbers, buffer stops, platforms, the ground polygon,
roads, buildings (gable roofs on small house-like ones), vegetation zones and single trees, fences (OSM barrier=fence/wall; give the
*_barriers.json.gz file as a second --json), props (dumpsters, bags, boxes by buildings) and connectors (te/world/connector.hpp) at every exit of the track through the
polygon boundary. Axes: x = east, z = south, metres from the origin (polygon centroid unless --origin).
Data (c) OpenStreetMap contributors, ODbL.
"""

import argparse
import json
import math
import os
import random
import sys
import unicodedata
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import osm_station as osm  # noqa: E402

CONNECTOR_LENGTH = 50.0
CONNECTOR_SPACING = 4.0
CONNECTOR_STRIP_WIDTH = 30.0
MIRRORS = ["https://overpass.private.coffee/api/interpreter", "https://overpass-api.de/api/interpreter"]
FETCH_MARGIN = 300.0
STATION_SEARCH = 15000.0
EXIT_GROUP_DIST = 10.0
EXIT_GROUP_ANGLE = 20.0
NAME_ANGLE = 35.0
TRANSITION_LENGTHS = (40.0, 50.0, 60.0, 80.0, 100.0, 120.0, 150.0)
TRANSITION_GOOD_RADIUS = 1000.0
TRANSITION_WARN_RADIUS = 300.0
TREE_TRACK_CLEAR = 6.0
TREE_ROAD_CLEAR = 2.0
BUILDING_TRACK_CLEAR = 3.0
TREES_PER_LINE = 16
ELECTRIFIED = ("contact_line", "yes", "rail")
CONTACT_WIRE_Y = 6.05       # contact wire above the ground (rail head 0.45 + 5.6) [m]
MESSENGER_WIRE_Y = 6.9
MAST_SPACING = 55.0
MAST_OFFSET = 3.2           # mast to track axis [m]
SIGNAL_OFFSET = 2.4
LAMP_SPACING = 25.0
PLATFORM_JOIN_GAP = 6.0     # pieces closer than this are one platform
PLATFORM_SNAP_REACH = 30.0  # track search radius for platform snapping [m]
PLATFORM_EDGE = 1.75        # platform edge to track axis, at least [m]
PLATFORM_PARALLEL = 0.94    # cos of the largest angle between a platform and its track
ZONE_OPEN = 10.0             # trees per hectare on the whole tile (te::world::VegetationZone)
ZONE_FOREST = 250.0
NO_TREE_LANDUSE = ("farmland", "railway", "industrial", "commercial", "retail", "construction", "garages",
                   "quarry", "landfill", "brownfield", "allotments", "cemetery", "military")
GAUGE = "1435"
RAIL_HEAD = 0.45  # y of the rail head above the ground (game/src/demo_track.hpp kTrackHeight)

ROAD_WIDTH = {
    "motorway": 11.0, "trunk": 8.0, "primary": 8.0, "secondary": 7.0, "tertiary": 6.5,
    "residential": 5.5, "unclassified": 5.5, "road": 5.5, "living_street": 5.0, "busway": 6.5,
    "service": 3.5, "track": 3.0, "footway": 2.0, "path": 2.0, "cycleway": 2.0, "pedestrian": 2.0,
    "bridleway": 2.0,
}
LOW_BUILDINGS = {"garage", "garages", "shed", "carport", "hut", "kiosk", "cabin", "toilets"}
TALL_BUILDINGS = {"apartments", "dormitory", "hotel", "office", "hospital"}
HOUSE_BUILDINGS = {"house", "detached", "semidetached_house", "terrace", "bungalow", "farm", "cabin", "hut", "shed",
                   "residential", "static_caravan", "chapel"}
HOUSE_MAX_AREA = 400.0      # m2: bigger footprints keep a flat roof
HOUSE_MAX_HEIGHT = 12.0
HOUSE_RECT_FILL = 0.75      # footprint area / oriented bounding box area: only near-rectangular houses
ROOF_PITCH = 0.7            # ridge height / half width (35 deg)
FENCE_TRACK_CLEAR = 3.0
PROP_SPACING = 40.0         # m between dumpsters along building rows



def warn(msg):
    print("warning:", msg, file=sys.stderr)


def ascii_name(s):
    s = s.replace("ł", "l").replace("Ł", "L")
    s = unicodedata.normalize("NFKD", s)
    return "".join(c for c in s if ord(c) < 128 and not unicodedata.combining(c)).strip()


def slug(s):
    return "_".join(ascii_name(s).lower().split()) or "station"


# ---------------------------------------------------------------- geometry

def sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def add(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1]


def point_in_ring(p, ring):
    x, z = p
    inside = False
    j = len(ring) - 1
    for i in range(len(ring)):
        xi, zi = ring[i]
        xj, zj = ring[j]
        if (zi > z) != (zj > z) and x < (xj - xi) * (z - zi) / (zj - zi) + xi:
            inside = not inside
        j = i
    return inside


def seg_seg_t(a, b, c, d):
    """Parameter t on a->b where it crosses c->d, or None."""
    r, s = sub(b, a), sub(d, c)
    den = r[0] * s[1] - r[1] * s[0]
    if abs(den) < 1e-12:
        return None
    q = sub(c, a)
    t = (q[0] * s[1] - q[1] * s[0]) / den
    u = (q[0] * r[1] - q[1] * r[0]) / den
    return t if 0.0 <= t <= 1.0 and 0.0 <= u <= 1.0 else None


def ring_crossings(a, b, ring):
    ts = []
    for i in range(len(ring)):
        t = seg_seg_t(a, b, ring[i], ring[(i + 1) % len(ring)])
        if t is not None and 1e-9 < t < 1 - 1e-9:
            ts.append(t)
    return sorted(ts)


def dist_point_seg(p, a, b):
    ab = sub(b, a)
    l2 = dot(ab, ab)
    t = 0.0 if l2 < 1e-12 else max(0.0, min(1.0, dot(sub(p, a), ab) / l2))
    return math.dist(p, add(a, ab, t))


def polyline_length(pts):
    return sum(math.dist(u, v) for u, v in zip(pts, pts[1:]))


def ring_area_centroid(ring):
    a = cx = cz = 0.0
    for i in range(len(ring)):
        x0, z0 = ring[i]
        x1, z1 = ring[(i + 1) % len(ring)]
        c = x0 * z1 - x1 * z0
        a += c
        cx += (x0 + x1) * c
        cz += (z0 + z1) * c
    if abs(a) < 1e-12:
        return (sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring))
    return (cx / (3 * a), cz / (3 * a))


def buffer_polyline(pts, pad):
    """Ring around a polyline, `pad` to each side (ends cut square)."""
    left, right = [], []
    for i, p in enumerate(pts):
        a, b = pts[max(i - 1, 0)], pts[min(i + 1, len(pts) - 1)]
        dx, dz = b[0] - a[0], b[1] - a[1]
        n = math.hypot(dx, dz) or 1.0
        nx, nz = -dz / n * pad, dx / n * pad
        left.append((p[0] + nx, p[1] + nz))
        right.append((p[0] - nx, p[1] - nz))
    return left + right[::-1]


def platform_distance(pc, p):
    """Distance of p from a platform piece rectangle (0 inside), as te::world::platformDistance."""
    (x0, z0), (x1, z1), w = pc
    L = math.hypot(x1 - x0, z1 - z0)
    if L < 1e-9:
        return math.dist(p, (x0, z0))
    ux, uz = (x1 - x0) / L, (z1 - z0) / L
    along = (p[0] - x0) * ux + (p[1] - z0) * uz
    across = abs(-(p[0] - x0) * uz + (p[1] - z0) * ux)
    return math.hypot(max(-along, along - L, 0.0), max(across - w / 2, 0.0))


def clip_ring_box(ring, box):
    """Sutherland-Hodgman clip of a ring to an axis-aligned box (x0, z0, x1, z1)."""
    for axis, limit, keep_less in ((0, box[0], False), (0, box[2], True), (1, box[1], False), (1, box[3], True)):
        inside = (lambda p: p[axis] <= limit) if keep_less else (lambda p: p[axis] >= limit)  # noqa: E731
        out = []
        for i, cur in enumerate(ring):
            prev = ring[i - 1]
            if inside(cur) != inside(prev):
                t = (limit - prev[axis]) / (cur[axis] - prev[axis])
                out.append((prev[0] + (cur[0] - prev[0]) * t, prev[1] + (cur[1] - prev[1]) * t))
            if inside(cur):
                out.append(cur)
        ring = out
        if not ring:
            break
    return ring


def polygon_area(ring):
    """Signed area (x, z), as te::world::polygonArea."""
    return 0.5 * sum(ring[i][0] * ring[(i + 1) % len(ring)][1] - ring[(i + 1) % len(ring)][0] * ring[i][1]
                     for i in range(len(ring)))


def obb_width(ring, area):
    """Shorter side of the smallest bounding rectangle aligned with one of the edges, and area / its area."""
    best = None
    for i in range(len(ring)):
        a, b = ring[i], ring[(i + 1) % len(ring)]
        L = math.dist(a, b)
        if L < 1e-6:
            continue
        u = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
        su = [p[0] * u[0] + p[1] * u[1] for p in ring]
        sv = [-p[0] * u[1] + p[1] * u[0] for p in ring]
        w, h = max(su) - min(su), max(sv) - min(sv)
        if best is None or w * h < best[0]:
            best = (w * h, min(w, h))
    if best is None or best[0] < 1e-6:
        return 0.0, 0.0
    return best[1], area / best[0]


class SegIndex:
    """Line pieces with a padding each, bucketed on a grid. clearance(p) = min(distance - pad)."""

    def __init__(self, cell=25.0):
        self.cell = cell
        self.cells = {}
        self.maxpad = 0.0

    def add(self, a, b, pad=0.0):
        self.maxpad = max(self.maxpad, pad)
        c = self.cell
        for ix in range(int(math.floor(min(a[0], b[0]) / c)), int(math.floor(max(a[0], b[0]) / c)) + 1):
            for iz in range(int(math.floor(min(a[1], b[1]) / c)), int(math.floor(max(a[1], b[1]) / c)) + 1):
                self.cells.setdefault((ix, iz), []).append((a, b, pad))

    def add_polyline(self, pts, pad=0.0):
        for a, b in zip(pts, pts[1:]):
            self.add(a, b, pad)

    def clearance(self, p, reach):
        """min(distance - pad) over pieces within reach (+ pad) of p, or +inf."""
        r = reach + self.maxpad
        c = self.cell
        best = math.inf
        seen = set()
        for ix in range(int(math.floor((p[0] - r) / c)), int(math.floor((p[0] + r) / c)) + 1):
            for iz in range(int(math.floor((p[1] - r) / c)), int(math.floor((p[1] + r) / c)) + 1):
                for item in self.cells.get((ix, iz), ()):
                    if id(item) in seen:
                        continue
                    seen.add(id(item))
                    best = min(best, dist_point_seg(p, item[0], item[1]) - item[2])
        return best

    def pieces_near(self, lo, hi):
        c = self.cell
        out = {}
        for ix in range(int(math.floor(lo[0] / c)), int(math.floor(hi[0] / c)) + 1):
            for iz in range(int(math.floor(lo[1] / c)), int(math.floor(hi[1] / c)) + 1):
                for item in self.cells.get((ix, iz), ()):
                    out[id(item)] = item
        return list(out.values())


def clip_polyline(pts, keep, step=1.0, min_len=3.0):
    """Split a polyline into the runs where keep(p) holds (cut points found by bisection)."""
    runs, cur = [], None

    def edge(a, b, ka):
        lo, hi = 0.0, 1.0
        for _ in range(30):
            m = (lo + hi) / 2
            if keep(add(a, sub(b, a), m)) == ka:
                lo = m
            else:
                hi = m
        return add(a, sub(b, a), (lo + hi) / 2)

    if keep(pts[0]):
        cur = [pts[0]]
    for a, b in zip(pts, pts[1:]):
        n = max(1, math.ceil(math.dist(a, b) / step))
        prev, kprev = a, keep(a)
        for i in range(1, n + 1):
            q = add(a, sub(b, a), i / n)
            kq = keep(q)
            if kq != kprev:
                x = edge(prev, q, kprev)
                if kprev:
                    cur.append(x)
                    runs.append(cur)
                    cur = None
                else:
                    cur = [x]
            prev, kprev = q, kq
        if cur is not None:
            cur.append(b)
    if cur is not None:
        runs.append(cur)
    out = []
    for r in runs:
        r2 = [r[0]]
        for p in r[1:]:
            if math.dist(p, r2[-1]) > 0.05:
                r2.append(p)
        if len(r2) >= 2 and polyline_length(r2) >= min_len:
            out.append(r2)
    return out


def cubic_d1(c, t):
    p0, p1, p2, p3 = c
    u = 1 - t
    return tuple(3 * u * u * (p1[i] - p0[i]) + 6 * u * t * (p2[i] - p1[i]) + 3 * t * t * (p3[i] - p2[i]) for i in (0, 1))


def cubic_d2(c, t):
    p0, p1, p2, p3 = c
    return tuple(6 * (1 - t) * (p2[i] - 2 * p1[i] + p0[i]) + 6 * t * (p3[i] - 2 * p2[i] + p1[i]) for i in (0, 1))


def cubic_min_radius(c, n=40):
    r = math.inf
    for i in range(n + 1):
        d1, d2 = cubic_d1(c, i / n), cubic_d2(c, i / n)
        cross = abs(d1[0] * d2[1] - d1[1] * d2[0])
        v = math.hypot(*d1)
        if cross > 1e-12:
            r = min(r, v ** 3 / cross)
    return r


def cubic_split(c, t):
    p0, p1, p2, p3 = c
    lerp = lambda a, b: add(a, sub(b, a), t)  # noqa: E731
    a, b, cc = lerp(p0, p1), lerp(p1, p2), lerp(p2, p3)
    d, e = lerp(a, b), lerp(b, cc)
    f = lerp(d, e)
    return (p0, a, d, f), (f, e, cc, p3)


def cubic_pieces(c, n):
    out = []
    for i in range(n, 1, -1):
        left, c = cubic_split(c, 1.0 / i)
        out.append(left)
    out.append(c)
    return out


def cubic_length(c, n=32):
    pts = [osm.bezier(*c, i / n) for i in range(n + 1)]
    return polyline_length(pts)


def cubic_points(c, step=2.0):
    n = max(2, math.ceil(cubic_length(c, 16) / step))
    return [osm.bezier(*c, i / n) for i in range(n + 1)]


# ---------------------------------------------------------------- input

def read_polygon(path):
    with open(path, encoding="utf-8") as f:
        g = json.load(f)
    props = {}
    if g.get("type") == "FeatureCollection":
        g = next(ft for ft in g["features"] if ft.get("geometry", {}).get("type") in ("Polygon", "MultiPolygon"))
    if g.get("type") == "Feature":
        props = g.get("properties") or {}
        g = g["geometry"]
    coords = g["coordinates"]
    if g["type"] == "MultiPolygon":
        coords = coords[0]
    ring = [(float(p[0]), float(p[1])) for p in coords[0]]
    if len(ring) > 1 and ring[0] == ring[-1]:
        ring = ring[:-1]
    if len(ring) < 3:
        raise SystemExit("polygon needs at least 3 points")
    return ring, props


def overpass_query(s, w, n, e, ws, ww, wn, we):
    b = f"({s:.6f},{w:.6f},{n:.6f},{e:.6f})"
    wide = f"({ws:.6f},{ww:.6f},{wn:.6f},{we:.6f})"
    return ("[out:json][timeout:180];("
            f'way["railway"="rail"]{b};node["railway"~"^(switch|buffer_stop)$"]{b};'
            f'way["railway"="platform"]{b};way["public_transport"="platform"]["train"="yes"]{b};'
            f'way["building"]{b};way["highway"]{b};'
            f'nwr["landuse"]{b};nwr["natural"~"^(wood|water|wetland|beach)$"]{b};nwr["leisure"]{b};'
            f'node["natural"="tree"]{b};'
            f'way["barrier"~"^(fence|wall)$"]{b};'
            ");out body;>;out skel qt;"
            f'node["railway"~"^(station|halt)$"]{wide};out body;')


def fetch(query, mirrors):
    body = urllib.parse.urlencode({"data": query}).encode("utf-8")
    last = None
    for url in mirrors:
        try:
            print("overpass:", url, flush=True)
            req = urllib.request.Request(url, data=body, headers={"User-Agent": "TEngine-station-gen"})
            with urllib.request.urlopen(req, timeout=240) as r:
                return r.read().decode("utf-8")
        except Exception as ex:  # noqa: BLE001
            warn(f"{url}: {ex}")
            last = ex
    raise SystemExit(f"Overpass failed: {last}")


# ---------------------------------------------------------------- generator

def merge_elements(data):
    """One element per (type, id); tags of duplicates (e.g. `out body` + `out skel`) are merged."""
    out = {}
    for el in data["elements"]:
        key = (el["type"], el["id"])
        if key in out:
            old = out[key]
            tags = {**el.get("tags", {}), **old.get("tags", {})}
            merged = {**el, **old}
            if tags:
                merged["tags"] = tags
            out[key] = merged
        else:
            out[key] = el
    return {"elements": list(out.values())}


class Generator:
    def __init__(self, data, ring_lonlat, lat0, lon0, name, seed=785, start_track="1", exit_names=None):
        self.exit_names = dict(exit_names or {})
        data = merge_elements(data)
        self.data = data
        self.lat0, self.lon0 = lat0, lon0
        self.name = name
        self.seed = seed
        self.start_track = start_track
        kx = 111320.0 * math.cos(math.radians(lat0))
        self.ring = [((lon - lon0) * kx, -(lat - lat0) * 110540.0) for lon, lat in ring_lonlat]
        self.pos, self.switch_ref = osm.project(data, lat0, lon0)
        self.node_tags = {el["id"]: el.get("tags", {}) for el in data["elements"] if el["type"] == "node"}
        self.ways = {el["id"]: el for el in data["elements"] if el["type"] == "way"}
        self.next_id = -1
        self.warnings = []

    def warn(self, msg):
        self.warnings.append(msg)
        warn(msg)

    def inside(self, p):
        return point_in_ring(p, self.ring)

    def on_boundary(self, p, eps=0.01):
        n = len(self.ring)
        return (not self.inside(p)) or any(dist_point_seg(p, self.ring[i], self.ring[(i + 1) % n]) < eps for i in range(n))

    def new_node(self, p):
        nid = self.next_id
        self.next_id -= 1
        self.pos[nid] = p
        return nid

    # ---- tracks

    def build_graph(self):
        adj, edge_track = {}, {}
        self.edge_tags = {}
        self.boundary = set()
        skipped = {}
        for el in self.data["elements"]:
            tags = el.get("tags", {})
            if el["type"] != "way" or tags.get("railway") != "rail":
                continue
            gauge = tags.get("gauge", GAUGE)
            if gauge != GAUGE:
                skipped[gauge] = skipped.get(gauge, 0) + 1
                continue
            track = tags.get("railway:track_ref", "")
            ids = [n for n in el["nodes"] if n in self.pos]
            for u, v in zip(ids, ids[1:]):
                if u == v:
                    continue
                a, b = self.pos[u], self.pos[v]
                ts = ring_crossings(a, b, self.ring)
                chain = [u] + [self.new_node(add(a, sub(b, a), t)) for t in ts] + [v]
                self.boundary.update(chain[1:-1])
                for p, q in zip(chain, chain[1:]):
                    mid = add(self.pos[p], sub(self.pos[q], self.pos[p]), 0.5)
                    if self.inside(mid):
                        osm.add_edge(adj, edge_track, p, q, track)
                        self.edge_tags[frozenset((p, q))] = tags
                        self.boundary.update(n for n in (p, q) if n >= 0 and self.on_boundary(self.pos[n]))
        for g, n in sorted(skipped.items()):
            self.warn(f"skipped {n} way(s) with gauge {g}")
        self.adj = adj
        self.edges = [list(e) for e in osm.walk_edges(adj, edge_track, self.pos)]

    def path_pts(self, path):
        return [self.pos[n] for n in path]

    def exit_dir(self, pts, back=30.0):
        """Outward direction at the end of a polyline, averaged over the last `back` metres."""
        end, acc = pts[-1], 0.0
        q = pts[-2]
        for i in range(len(pts) - 1, 0, -1):
            acc += math.dist(pts[i], pts[i - 1])
            q = pts[i - 1]
            if acc >= back:
                break
        return osm.norm(sub(end, q))

    def find_exits(self):
        cross = []
        for ei, (path, _) in enumerate(self.edges):
            for end in (0, 1):
                node = path[-1] if end else path[0]
                if node not in self.boundary:
                    continue
                pts = self.path_pts(path if end else path[::-1])
                tags = self.edge_tags.get(frozenset((path[0], path[1])), {})
                cross.append({"ei": ei, "end": end, "b": pts[-1], "f": self.exit_dir(pts),
                              "len": polyline_length(pts), "tags": tags})
        # Yard tracks, sidings and spurs never get a connector: they end at the boundary with a buffer stop.
        self.stub_ends = [(c["ei"], c["end"]) for c in cross if c["tags"].get("service")]
        cross = [c for c in cross if not c["tags"].get("service")]
        parent = list(range(len(cross)))

        def root(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i

        cos_lim = math.cos(math.radians(EXIT_GROUP_ANGLE))
        for i in range(len(cross)):
            for j in range(i + 1, len(cross)):
                if math.dist(cross[i]["b"], cross[j]["b"]) <= EXIT_GROUP_DIST and dot(cross[i]["f"], cross[j]["f"]) >= cos_lim:
                    parent[root(i)] = root(j)
        groups = {}
        for i in range(len(cross)):
            groups.setdefault(root(i), []).append(cross[i])
        chunks = []
        for g in groups.values():
            if len(g) > 2:
                # Wide exits (many parallel tracks) become several connectors of adjacent pairs.
                d = osm.norm((sum(c["f"][0] for c in g), sum(c["f"][1] for c in g)))
                g.sort(key=lambda c: -dot(c["b"], (d[1], -d[0])))
                self.warn(f"exit at ({g[0]['b'][0]:.0f}, {g[0]['b'][1]:.0f}) has {len(g)} tracks: "
                          f"{(len(g) + 1) // 2} connectors")
                chunks += [g[i:i + 2] for i in range(0, len(g), 2)]
            else:
                chunks.append(g)
        exits = []
        for g in chunks:
            d = osm.norm((sum(c["f"][0] for c in g), sum(c["f"][1] for c in g)))
            left = (d[1], -d[0])
            base = (sum(c["b"][0] for c in g) / len(g), sum(c["b"][1] for c in g) / len(g))
            g.sort(key=lambda c: -dot(sub(c["b"], base), left))
            offs = [0.0] if len(g) == 1 else [CONNECTOR_SPACING / 2, -CONNECTOR_SPACING / 2]
            for c, o in zip(g, offs):
                c["outer"] = add(base, left, o)
                c["inner"] = add(c["outer"], d, -CONNECTOR_LENGTH)
            exits.append({"tracks": g, "d": d, "base": base})
        exits.sort(key=lambda e: (round(math.atan2(e["d"][0], -e["d"][1]), 6), e["base"]))
        self.exits = exits

    def cut_track(self, c, d):
        """Cut the track back from the boundary and make the transition to the connector inner end."""
        ei, end = c["ei"], c["end"]
        path = self.edges[ei][0] if end else self.edges[ei][0][::-1]
        pts = self.path_pts(path)
        cum = [0.0]
        for u, v in zip(pts, pts[1:]):
            cum.append(cum[-1] + math.dist(u, v))
        inner = c["inner"]
        best = None
        for lt in TRANSITION_LENGTHS:
            target = dot(inner, d) - lt
            hit = None
            for k in range(len(pts) - 1, 0, -1):
                a, b = pts[k - 1], pts[k]
                da, db = dot(a, d), dot(b, d)
                if da <= target <= db and db - da > 1e-9:
                    t = (target - da) / (db - da)
                    hit = (k - 1, t, cum[k - 1] + (cum[k] - cum[k - 1]) * t)
                    break
            if hit is None or hit[2] < 3.0:
                continue
            cand = self.transition(pts, cum, hit, inner, d)
            r = cubic_min_radius(cand[1])
            if best is None or r > best[0]:
                best = (r, hit, cand)
            if r >= TRANSITION_GOOD_RADIUS:
                break
        if best is None:
            s = min(3.0, cum[-1] / 2)
            k = max(i for i in range(len(cum) - 1) if cum[i] <= s)
            hit = (k, (s - cum[k]) / max(cum[k + 1] - cum[k], 1e-9), s)
            cand = self.transition(pts, cum, hit, inner, d)
            best = (cubic_min_radius(cand[1]), hit, cand)
            self.warn(f"exit track at ({c['b'][0]:.0f}, {c['b'][1]:.0f}): too little room for the transition")
        r, (k, t, s_c), (pc, curve, fc) = best
        if r < TRANSITION_WARN_RADIUS:
            self.warn(f"exit track at ({c['b'][0]:.0f}, {c['b'][1]:.0f}): transition radius {r:.0f} m")
        keep = [path[i] for i in range(k + 1) if s_c - cum[i] > 2.0 or i == 0]
        cid = self.new_node(pc)
        newpath = keep + [cid]
        self.edges[ei][0] = newpath if end else newpath[::-1]
        c["fc"] = fc
        c["curve"] = curve
        c["radius"] = r

    def transition(self, pts, cum, hit, inner, d):
        k, t, s_c = hit
        pc = add(pts[k], sub(pts[k + 1], pts[k]), t)

        def at(s):
            s = max(0.0, min(cum[-1], s))
            i = max(j for j in range(len(cum) - 1) if cum[j] <= s) if s < cum[-1] else len(cum) - 2
            u = (s - cum[i]) / max(cum[i + 1] - cum[i], 1e-9)
            return add(pts[i], sub(pts[i + 1], pts[i]), u)

        fc = osm.norm(sub(at(s_c + 5.0), at(s_c - 5.0)))
        h = math.dist(pc, inner) / 3.0
        curve = (pc, add(pc, fc, h), add(inner, d, -h), inner)
        return pc, curve, fc

    def densify(self, step=40.0):
        for e in self.edges:
            path = e[0]
            out = [path[0]]
            for u, v in zip(path, path[1:]):
                a, b = self.pos[u], self.pos[v]
                n = math.ceil(math.dist(a, b) / step)
                for i in range(1, n):
                    out.append(self.new_node(add(a, sub(b, a), i / n)))
                out.append(v)
            e[0] = out

    def build_tracks(self):
        self.build_graph()
        self.find_exits()
        for ex in self.exits:
            for c in ex["tracks"]:
                self.cut_track(c, ex["d"])
        self.densify()
        tangent_at, self.switches = osm.switches_and_tangents(self.edges, self.pos, self.switch_ref)
        for ex in self.exits:
            for c in ex["tracks"]:
                tangent_at[(c["ei"], c["end"])] = (-c["fc"][0], -c["fc"][1])
        self.segs, self.edge_segs = osm.fit_edges(self.edges, self.pos, tangent_at)
        self.joints = []
        for ids in self.edge_segs:
            self.joints += [((u, 1), (v, 0)) for u, v in zip(ids, ids[1:])]
        self.connector_segs = set()
        for ex in self.exits:
            for c in ex["tracks"]:
                track = self.edges[c["ei"]][1]
                prev = self.edge_end(c["ei"], c["end"])
                if prev is None:
                    self.warn("exit track vanished after the cut")
                    continue
                n = max(1, math.ceil(cubic_length(c["curve"]) / osm.MAX_PIECE))
                c["first_seg"] = len(self.segs)
                for piece in cubic_pieces(c["curve"], n):
                    sid = self.add_seg(piece, track)
                    self.joints.append((prev, (sid, 0)))
                    prev = (sid, 1)
                a, b = c["inner"], c["outer"]
                sid = self.add_seg((a, add(a, sub(b, a), 1 / 3), add(a, sub(b, a), 2 / 3), b), track)
                self.connector_segs.add(sid)
                self.joints.append((prev, (sid, 0)))
                c["seg"] = sid
                c["strip"] = [p for s in range(c["first_seg"], sid + 1) for p in cubic_points(self.segs[s][:4])]
            ex["name"] = self.exit_name(ex)

    def add_seg(self, c, track):
        self.segs.append((*c, track))
        return len(self.segs) - 1

    def edge_end(self, ei, end):
        ids = self.edge_segs[ei]
        if not ids:
            return None
        return (ids[0], 0) if end == 0 else (ids[-1], 1)

    def exit_name(self, ex):
        bearing = math.degrees(math.atan2(ex["d"][0], -ex["d"][1])) % 360
        compass = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][int((bearing + 22.5) // 45) % 8]
        refs = sorted({c["tags"].get("ref", "") for c in ex["tracks"]} - {""})
        line = f"{compass}:{refs[0]}" if refs else ""
        for key in (line, compass):
            if key in self.exit_names:
                return ascii_name(self.exit_names[key])
        best = None
        for el in self.data["elements"]:
            tags = el.get("tags", {})
            if el["type"] != "node" or tags.get("railway") not in ("station", "halt") or not tags.get("name"):
                continue
            p = self.pos[el["id"]]
            if self.inside(p):
                continue
            v = sub(p, ex["base"])
            dist = math.hypot(*v)
            if dist < 1.0 or dist > STATION_SEARCH * 1.5:
                continue
            if dot(v, ex["d"]) / dist < math.cos(math.radians(NAME_ANGLE)):
                continue
            key = (tags["railway"] != "station", dist)
            if best is None or key < best[0]:
                best = (key, tags["name"])
        if best:
            return ascii_name(best[1])
        return f"{compass} linia {refs[0]}" if refs else compass

    # ---- indexes

    def build_indexes(self):
        self.track_index = SegIndex()
        for s in self.segs:
            self.track_index.add_polyline(cubic_points(s[:4]))
        self.strip_index = SegIndex()
        half = CONNECTOR_STRIP_WIDTH / 2
        for ex in self.exits:
            pad = half - (CONNECTOR_SPACING / 2 if len(ex["tracks"]) == 2 else 0.0)
            for c in ex["tracks"]:
                if "strip" in c:
                    self.strip_index.add_polyline(c["strip"], pad)

    def in_strip(self, p):
        return self.strip_index.clearance(p, 1.0) < 0.0

    # ---- scenery

    def way_pts(self, way):
        return [self.pos[n] for n in way["nodes"] if n in self.pos]

    def build_roads(self):
        self.roads = []
        for w in self.ways.values():
            tags = w.get("tags", {})
            hw = tags.get("highway")
            if not hw or tags.get("area") == "yes" or tags.get("tunnel") in ("yes", "building_passage"):
                continue
            width = ROAD_WIDTH.get(hw[:-5] if hw.endswith("_link") else hw)
            if width is None:
                continue
            pts = self.way_pts(w)
            if len(pts) < 2:
                continue
            for run in clip_polyline(pts, lambda p: self.inside(p) and not self.in_strip(p)):
                self.roads.append((width, run))
        self.road_index = SegIndex()
        for width, run in self.roads:
            self.road_index.add_polyline(run, width / 2)

    def building_height(self, tags):
        def num(v):
            try:
                return float(str(v).replace(",", ".").split()[0].rstrip("m"))
            except (ValueError, IndexError):
                return None
        h = num(tags.get("height")) if tags.get("height") else None
        if h and h > 0:
            return h
        lv = num(tags.get("building:levels")) if tags.get("building:levels") else None
        if lv and lv > 0:
            return lv * 3.0 + 1.0
        kind = tags.get("building", "yes")
        if kind in LOW_BUILDINGS:
            return 4.0
        if kind in TALL_BUILDINGS:
            return 15.0
        return 8.0

    def building_ok(self, ring):
        if not all(self.inside(p) for p in ring) or any(self.in_strip(p) for p in ring):
            return False
        for i in range(len(ring)):
            if ring_crossings(ring[i], ring[(i + 1) % len(ring)], self.ring):
                return False
        lo = (min(p[0] for p in ring) - 5, min(p[1] for p in ring) - 5)
        hi = (max(p[0] for p in ring) + 5, max(p[1] for p in ring) + 5)
        for a, b, _ in self.track_index.pieces_near(lo, hi):
            if point_in_ring(a, ring):
                return False
            for i in range(len(ring)):
                u, v = ring[i], ring[(i + 1) % len(ring)]
                if (dist_point_seg(u, a, b) < BUILDING_TRACK_CLEAR or dist_point_seg(a, u, v) < BUILDING_TRACK_CLEAR
                        or seg_seg_t(a, b, u, v) is not None):
                    return False
        return True

    def build_buildings(self):
        self.buildings = []
        self.bld_index = []
        skipped = 0
        for w in self.ways.values():
            tags = w.get("tags", {})
            if not tags.get("building") or tags["building"] == "no":
                continue
            if len(w["nodes"]) < 4 or w["nodes"][0] != w["nodes"][-1]:
                continue
            ring = self.way_pts(w)[:-1]
            if len(ring) < 3:
                continue
            if not self.building_ok(ring):
                skipped += 1
                continue
            h = self.building_height(tags)
            self.buildings.append((h, ring, self.house_roof(tags, h, ring)))
        self.buildings_skipped = skipped
        self.bld_cells = {}
        for bi, (_, ring, _) in enumerate(self.buildings):
            for ix in range(int(min(p[0] for p in ring) // 25), int(max(p[0] for p in ring) // 25) + 1):
                for iz in range(int(min(p[1] for p in ring) // 25), int(max(p[1] for p in ring) // 25) + 1):
                    self.bld_cells.setdefault((ix, iz), []).append(bi)

    def house_roof(self, tags, h, ring):
        """Ridge height of a gable roof for house-like buildings (0 = flat): small, low, near-rectangular."""
        kind = tags.get("building", "yes")
        if tags.get("roof:shape") == "flat" or h > HOUSE_MAX_HEIGHT:
            return 0.0
        area = abs(polygon_area(ring))
        if area > HOUSE_MAX_AREA or (kind not in HOUSE_BUILDINGS and not (kind == "yes" and area < 160.0 and h <= 9.0)):
            return 0.0
        width, fill = obb_width(ring, area)
        if fill < HOUSE_RECT_FILL:
            return 0.0
        return round(min(5.0, max(1.5, width * 0.5 * ROOF_PITCH)), 2)

    def fence_kind(self, tags, pts):
        """0 metal mesh, 1 concrete slabs, 2 brick, 3 wood (mods/scenery/fences/fences.txt)."""
        ft, mat = tags.get("fence_type", ""), tags.get("material", "")
        if mat == "brick" or ft == "brick":
            return 2
        if mat == "wood" or ft in ("wood", "board", "picket", "split_rail", "palisade", "hedge"):
            return 3
        if ft in ("concrete", "wall", "panel") or mat == "concrete":
            return 1
        if tags["barrier"] == "wall":
            near_rail = min(self.track_index.clearance(q, 40.0) for q in pts) < 40.0
            return 1 if near_rail or tags.get("wall") == "noise_barrier" else 2
        if ft or mat:
            return 0
        mid = pts[len(pts) // 2]
        return 3 if self.near_house(mid, 15.0) else 0

    def near_house(self, p, reach):
        c = int(p[0] // 25), int(p[1] // 25)
        for ix in range(c[0] - 1, c[0] + 2):
            for iz in range(c[1] - 1, c[1] + 2):
                for bi in self.bld_cells.get((ix, iz), ()):
                    _, ring, roof = self.buildings[bi]
                    if roof > 0 and any(math.dist(p, q) < reach for q in ring):
                        return True
        return False

    def build_fences(self):
        """OSM barrier=fence/wall inside the polygon, clear of the tracks, with a kind from the tags (or the
        surroundings when untagged: wood by houses, concrete walls by the railway)."""
        self.fences = []
        for w in self.ways.values():
            tags = w.get("tags", {})
            if tags.get("barrier") not in ("fence", "wall"):
                continue
            pts = self.way_pts(w)
            if len(pts) < 2:
                continue
            kind = self.fence_kind(tags, pts)
            keep = lambda q: (self.inside(q) and not self.in_strip(q)  # noqa: E731
                              and self.track_index.clearance(q, FENCE_TRACK_CLEAR) >= 0.0)
            for run in clip_polyline(pts, keep):
                self.fences.append((kind, run))

    def build_props(self):
        """Dumpsters (and a bag or a box next to some) by residential buildings, picked with the seed."""
        rnd = random.Random(f"{self.seed}:props")
        self.props = []
        last = []
        for h, ring, roof in self.buildings:
            if h < 6.0:
                continue
            n = len(ring)
            i = max(range(n), key=lambda k: math.dist(ring[k], ring[(k + 1) % n]))
            a, b = ring[i], ring[(i + 1) % n]
            L = math.dist(a, b)
            if L < 8.0 or rnd.random() > 0.35:
                continue
            d = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
            out = (d[1], -d[0])
            if polygon_area(ring) < 0:
                out = (-out[0], -out[1])
            t = rnd.uniform(0.25, 0.75)
            p = (a[0] + d[0] * L * t + out[0] * 2.2, a[1] + d[1] * L * t + out[1] * 2.2)
            if (not self.inside(p) or self.in_strip(p) or self.in_building(p) or any(math.dist(p, q) < PROP_SPACING for q in last)
                    or self.track_index.clearance(p, 4.0) < 0.0 or self.road_index.clearance(p, 1.5) < 0.0):
                continue
            yaw = math.degrees(math.atan2(d[1], d[0]))
            self.props.append(("dumpster", p, -yaw))
            last.append(p)
            if rnd.random() < 0.5:
                q = (p[0] + d[0] * 1.9 + out[0] * 0.4, p[1] + d[1] * 1.9 + out[1] * 0.4)
                self.props.append((rnd.choice(("trash-bag", "cardboard-box", "barrel")), q, rnd.uniform(0, 360)))

    def electrified_segs(self):
        out = set()
        for ei, ids in enumerate(self.edge_segs):
            path = self.edges[ei][0]
            if any(self.edge_tags.get(frozenset((p, q)), {}).get("electrified") in ELECTRIFIED for p, q in zip(path, path[1:])):
                out.update(ids)
        for ex in self.exits:
            for c in ex["tracks"]:
                if "seg" not in c:
                    continue
                path = self.edges[c["ei"]][0]
                if any(self.edge_tags.get(frozenset((p, q)), {}).get("electrified") in ELECTRIFIED for p, q in zip(path, path[1:])):
                    out.update(range(c["first_seg"], c["seg"] + 1))
        return out

    def lineside_clear(self, p, need):
        """p is at least `need` from every track axis, off platforms, roads and buildings."""
        return (self.inside(p) and self.track_index.clearance(p, need) >= need
                and not any(platform_distance(pc, p) < 0.3 for pc in self.platforms)
                and self.road_index.clearance(p, 0.5) >= 0.5 and not self.in_building(p))

    def build_lineside(self):
        """Catenary (wires + masts) on electrified tracks, signals from OSM, lamps, benches and shelters on
        platforms. Masts, signals and platform furniture are props (models from tools/psx_models.py)."""
        self.wires = []
        rnd = random.Random(f"{self.seed}:lineside")
        for sid in sorted(self.electrified_segs()):
            c = self.segs[sid][:4]
            pts = cubic_points(c, 5.0)
            self.wires.append((CONTACT_WIRE_Y, pts))
            self.wires.append((MESSENGER_WIRE_Y, pts))
            L = cubic_length(c)
            n = int(L // MAST_SPACING)
            for k in range(n):
                t = (k + 0.5) / n
                q = osm.bezier(*c, t)
                f = osm.norm(sub(osm.bezier(*c, min(1.0, t + 0.01)), osm.bezier(*c, max(0.0, t - 0.01))))
                right = (-f[1], f[0])
                for sgn in (1.0, -1.0):
                    m = (q[0] + right[0] * sgn * MAST_OFFSET, q[1] + right[1] * sgn * MAST_OFFSET)
                    if self.lineside_clear(m, MAST_OFFSET - 0.05) and self.track_index.clearance(m, 6.0) >= MAST_OFFSET - 0.05:
                        to = (q[0] - m[0], q[1] - m[1])
                        self.props.append(("catenary_mast", m, math.degrees(math.atan2(-to[1], to[0]))))
                        break
        on_way = {}
        for el in self.data["elements"]:
            if el["type"] == "way" and el.get("tags", {}).get("railway") == "rail":
                for i, n in enumerate(el["nodes"]):
                    on_way.setdefault(n, (el, i))
        for el in self.data["elements"]:
            tags = el.get("tags", {})
            if el["type"] != "node" or tags.get("railway") != "signal" or el["id"] not in on_way or el["id"] not in self.pos:
                continue
            way, i = on_way[el["id"]]
            nodes = [n for n in way["nodes"] if n in self.pos]
            if len(nodes) < 2 or el["id"] not in nodes:
                continue
            i = nodes.index(el["id"])
            a, b = self.pos[nodes[max(i - 1, 0)]], self.pos[nodes[min(i + 1, len(nodes) - 1)]]
            t = osm.norm(sub(b, a))
            if tags.get("railway:signal:direction") == "backward":
                t = (-t[0], -t[1])
            side = -1.0 if tags.get("railway:signal:position") == "left" else 1.0
            p = self.pos[el["id"]]
            q = (p[0] - t[1] * side * SIGNAL_OFFSET, p[1] + t[0] * side * SIGNAL_OFFSET)
            if not self.lineside_clear(q, SIGNAL_OFFSET - 0.4):
                continue
            main = any(k.startswith(("railway:signal:main", "railway:signal:distant", "railway:signal:combined"))
                       for k in tags)
            shunt = any(k.startswith("railway:signal:shunting") for k in tags)
            model = "signal_shunt" if shunt and not main else "signal"
            self.props.append((model, q, math.degrees(math.atan2(t[0], t[1]))))
        along = 0.0
        prev_end = None
        shelter_done = set()
        for pi, ((x0, z0), (x1, z1), w) in enumerate(self.platforms):
            L = math.dist((x0, z0), (x1, z1))
            if L < 0.5:
                continue
            if prev_end is None or math.dist(prev_end, (x0, z0)) > 1.0:
                along = rnd.uniform(0.0, LAMP_SPACING / 2)
                run_id = pi
            prev_end = (x1, z1)
            d = ((x1 - x0) / L, (z1 - z0) / L)
            yaw = math.degrees(math.atan2(-d[1], d[0]))
            k = math.floor(along / LAMP_SPACING) + 1
            while k * LAMP_SPACING < along + L:
                s0 = k * LAMP_SPACING - along
                q = (x0 + d[0] * s0, z0 + d[1] * s0)
                if w >= 2.4:
                    self.props.append(("platform_lamp", q, yaw))
                    if k % 2 == 0 and w >= 3.2:
                        b = (q[0] + d[0] * LAMP_SPACING / 2, q[1] + d[1] * LAMP_SPACING / 2)
                        if s0 + LAMP_SPACING / 2 < L:
                            self.props.append(("bench", b, yaw + (180.0 if rnd.random() < 0.5 else 0.0)))
                    if k % 4 == 3 and w >= 5.0 and run_id not in shelter_done and s0 + 6.0 < L:
                        shelter_done.add(run_id)
                        c = (q[0] + d[0] * 5.0, q[1] + d[1] * 5.0)
                        self.props.append(("shelter", c, yaw + (180.0 if rnd.random() < 0.5 else 0.0)))
                k += 1
            along += L

    def in_building(self, p):
        return any(point_in_ring(p, self.buildings[bi][1]) for bi in self.bld_cells.get((int(p[0] // 25), int(p[1] // 25)), ()))

    def assemble_rings(self, way_ids):
        """Join ways into closed rings of points (by shared end nodes)."""
        chains = [list(self.ways[w]["nodes"]) for w in way_ids if w in self.ways]
        rings = []
        while chains:
            cur = chains.pop(0)
            changed = True
            while cur[0] != cur[-1] and changed:
                changed = False
                for i, c in enumerate(chains):
                    if c[0] == cur[-1]:
                        cur += c[1:]
                    elif c[-1] == cur[-1]:
                        cur += c[::-1][1:]
                    elif c[-1] == cur[0]:
                        cur = c + cur[1:]
                    elif c[0] == cur[0]:
                        cur = c[::-1] + cur[1:]
                    else:
                        continue
                    chains.pop(i)
                    changed = True
                    break
            if cur[0] == cur[-1]:
                pts = [self.pos[n] for n in cur[:-1] if n in self.pos]
                if len(pts) >= 3:
                    rings.append(pts)
        return rings

    def forests(self):
        def is_forest(tags):
            return tags.get("landuse") == "forest" or tags.get("natural") == "wood"
        out = []
        for el in self.data["elements"]:
            tags = el.get("tags", {})
            if not is_forest(tags):
                continue
            if el["type"] == "way" and len(el["nodes"]) >= 4 and el["nodes"][0] == el["nodes"][-1]:
                out.extend((r, []) for r in self.assemble_rings([el["id"]]))
            elif el["type"] == "relation" and tags.get("type") == "multipolygon":
                outer = [m["ref"] for m in el["members"] if m["type"] == "way" and m.get("role", "outer") in ("outer", "")]
                inner = [m["ref"] for m in el["members"] if m["type"] == "way" and m.get("role") == "inner"]
                holes = self.assemble_rings(inner)
                out.extend((r, holes) for r in self.assemble_rings(outer))
        return out

    def tree_ok(self, p):
        return (self.inside(p) and not self.in_strip(p)
                and self.track_index.clearance(p, TREE_TRACK_CLEAR) >= TREE_TRACK_CLEAR
                and self.road_index.clearance(p, TREE_ROAD_CLEAR) >= TREE_ROAD_CLEAR
                and not self.in_building(p))

    def build_trees(self):
        """Vegetation zones (te/world/scenery.hpp VegetationZone; the game places the trees from a hash):
        the whole tile rare, fields/industry/water/sports clearings, forests dense, forest holes clearings.
        Later zones win. Single OSM trees stay as tree records."""
        zones = [(ZONE_OPEN, list(self.ring))]
        zones += [(0.0, ring) for ring in self.open_land_blocked()]
        holes = []
        for outer, inner in self.forests():
            zones.append((ZONE_FOREST, outer))
            holes += inner
        zones += [(0.0, ring) for ring in holes]
        half = CONNECTOR_STRIP_WIDTH / 2
        for ex in self.exits:
            pad = half - (CONNECTOR_SPACING / 2 if len(ex["tracks"]) == 2 else 0.0)
            zones += [(0.0, buffer_polyline(c["strip"], pad)) for c in ex["tracks"] if "strip" in c]
        xs = [p[0] for p in self.ring]
        zs = [p[1] for p in self.ring]
        box = (min(xs), min(zs), max(xs), max(zs))

        def touches(r):
            return (min(p[0] for p in r) < box[2] and max(p[0] for p in r) > box[0]
                    and min(p[1] for p in r) < box[3] and max(p[1] for p in r) > box[1])
        cut = (box[0] - 20.0, box[1] - 20.0, box[2] + 20.0, box[3] + 20.0)
        zones = [(d, clip_ring_box(r, cut)) for d, r in zones if len(r) >= 3 and touches(r)]
        self.zones = [(d, r) for d, r in zones if len(r) >= 3 and abs(polygon_area(r)) >= 25.0]
        trees = []
        for el in self.data["elements"]:
            if el["type"] == "node" and el.get("tags", {}).get("natural") == "tree":
                p = self.pos[el["id"]]
                if self.tree_ok(p):
                    trees.append((random.Random(f"{self.seed}:tree:{el['id']}").randrange(3), p))
        self.trees = trees

    def open_land_blocked(self):
        """Rings where open-land trees do not go: fields, water, sports, industry, railway land."""
        out = []
        for el in self.data["elements"]:
            tags = el.get("tags", {})
            if not (tags.get("landuse") in NO_TREE_LANDUSE or tags.get("natural") in ("water", "wetland", "beach")
                    or tags.get("leisure") in ("pitch", "track", "stadium", "swimming_pool")
                    or tags.get("amenity") == "parking"):
                continue
            if el["type"] == "way" and len(el["nodes"]) >= 4 and el["nodes"][0] == el["nodes"][-1]:
                out.extend(self.assemble_rings([el["id"]]))
            elif el["type"] == "relation" and tags.get("type") == "multipolygon":
                out.extend(self.assemble_rings([m["ref"] for m in el["members"] if m["type"] == "way"
                                                and m.get("role", "outer") in ("outer", "")]))
        return out

    def align_to_track(self, pc, max_angle=35.0):
        """Turn a platform piece about its middle to run parallel to the nearest track (OSM outlines
        with ramps or uneven sides give skewed pieces). None: the piece runs across the track."""
        (x0, z0), (x1, z1), w = pc
        mid = ((x0 + x1) / 2, (z0 + z1) / 2)
        best = None
        for c in self.segs:
            for i in range(17):
                t = i / 16
                q = osm.bezier(*c[:4], t)
                d = math.dist(q, mid)
                if best is None or d < best[0]:
                    best = (d, c, t)
        if best is None:
            return pc
        _, c, t = best
        a, b = osm.bezier(*c[:4], max(0.0, t - 0.02)), osm.bezier(*c[:4], min(1.0, t + 0.02))
        f = osm.norm(sub(b, a))
        u = (x1 - x0, z1 - z0)
        L = math.hypot(*u)
        if L < 1e-6 or abs(dot(u, f)) / L < math.cos(math.radians(max_angle)):
            return None  # across the track: a ramp or a broken outline
        if dot(u, f) < 0:
            f = (-f[0], -f[1])
        h = L / 2
        return ((mid[0] - f[0] * h, mid[1] - f[1] * h), (mid[0] + f[0] * h, mid[1] + f[1] * h), w)

    def build_platforms(self):
        inside_pos = {k: v for k, v in self.pos.items() if k >= 0 and self.inside(v)}
        track_pts = osm.track_samples([s for s in self.segs])
        groups, prev_end = [], None
        for pc in osm.platforms(self.data, inside_pos):
            if prev_end is None or math.dist(prev_end, pc[0]) > 1e-6:
                groups.append([])
            prev_end = pc[1]
            mid = ((pc[0][0] + pc[1][0]) / 2, (pc[0][1] + pc[1][1]) / 2)
            if osm.near_track(track_pts, mid, pc[2]):
                a = self.align_to_track(pc)
                c = osm.clear_track(track_pts, a) if a else None
                groups[-1].append(c)
            else:
                groups[-1].append(None)
        runs = []
        for g in groups:
            run = []
            for c in g + [None]:
                if c and run and math.dist(run[-1][1], c[0]) > PLATFORM_JOIN_GAP:
                    runs.append(self.snap_platform(run, track_pts))
                    run = []
                if c:
                    run.append(c)
                elif run:
                    runs.append(self.snap_platform(run, track_pts))
                    run = []
        # OSM often maps one platform twice (area and line, or two ways): keep the longer copy.
        runs.sort(key=lambda r: -sum(math.dist(a, b) for a, b, _ in r))
        plat = []
        for r in runs:
            mids = [((a[0] + b[0]) / 2, (a[1] + b[1]) / 2) for a, b, _ in r]
            covered = sum(1 for m in mids if any(platform_distance(pc, m) < 1.0 for pc in plat))
            if r and covered * 2 < len(mids):
                plat += r
        self.platforms = plat

    def track_near(self, p, u, sign=0, target=None):
        """Nearest track point to p on a track running along u: (|lateral|, point, unit tangent along u,
        signed lateral); with sign, only points that have p on that side (looking along u); with target,
        the track whose lateral distance is closest to it (stays on one track along a platform)."""
        if not hasattr(self, "_plat_cells"):
            self._plat_cells = {}
            for c in self.segs:
                pts = cubic_points(c[:4])
                for a, b in zip(pts, pts[1:]):
                    for ix in range(int(min(a[0], b[0]) // 32), int(max(a[0], b[0]) // 32) + 1):
                        for iz in range(int(min(a[1], b[1]) // 32), int(max(a[1], b[1]) // 32) + 1):
                            self._plat_cells.setdefault((ix, iz), []).append((a, b))
        best = None
        cx, cz = int(p[0] // 32), int(p[1] // 32)
        for a, b in {ab for dx in (-1, 0, 1) for dz in (-1, 0, 1) for ab in self._plat_cells.get((cx + dx, cz + dz), ())}:
            ab = sub(b, a)
            L2 = dot(ab, ab)
            if L2 < 1e-12:
                continue
            t = dot(sub(p, a), ab) / L2
            if t < -0.05 or t > 1.05:
                continue
            t = max(0.0, min(1.0, t))
            q = (a[0] + ab[0] * t, a[1] + ab[1] * t)
            if math.dist(p, q) > PLATFORM_SNAP_REACH:
                continue
            f = osm.norm(ab)
            if abs(dot(f, u)) < PLATFORM_PARALLEL:
                continue
            if dot(f, u) < 0:
                f = (-f[0], -f[1])
            lat = (p[0] - q[0]) * -f[1] + (p[1] - q[1]) * f[0]
            if sign and lat * sign <= 0:
                continue
            key = abs(abs(lat) - target) if target is not None else abs(lat)
            if best is None or key < best[4]:
                best = (abs(lat), q, f, lat, key)
        return best[:4] if best else None

    def snap_platform(self, run, track_pts):
        """Pieces of one platform -> pieces at one distance from one track, one width, joined end to end
        (OSM outlines give each piece its own width and offset: steps at the joins)."""
        ends = [run[0][0]] + [((a[1][0] + b[0][0]) / 2, (a[1][1] + b[0][1]) / 2) for a, b in zip(run, run[1:])] + [run[-1][1]]
        dirs = [osm.norm(sub(b, a)) for a, b, _ in run]
        end_dirs = [dirs[0]] + [osm.norm((a[0] + b[0], a[1] + b[1])) for a, b in zip(dirs, dirs[1:])] + [dirs[-1]]
        mids = [((a[0][0] + a[1][0]) / 2, (a[0][1] + a[1][1]) / 2) for a in run]
        near = [self.track_near(m, u) for m, u in zip(mids, dirs)]
        votes = sum(n[3] for n in near if n)
        if not any(near):
            return run
        sign = 1.0 if votes >= 0 else -1.0
        width = sorted(c[2] for c in run)[len(run) // 2]
        side = [self.track_near(m, u, sign) for m, u in zip(mids, dirs)]
        offs = sorted(n[0] for n in side if n)
        if not offs:
            return run
        edge = max(offs[len(offs) // 2] - width / 2, PLATFORM_EDGE)
        base = []
        for e, u in zip(ends, end_dirs):
            n = self.track_near(e, u, sign, edge + width / 2)
            if not n:
                return run
            base.append(n)

        def pieces(w):
            off = edge + w / 2
            pts = [(q[0] - f[1] * sign * off, q[1] + f[0] * sign * off) for _, q, f, _ in base]
            return [(a, b, w) for a, b in zip(pts, pts[1:]) if math.dist(a, b) > 0.5]
        # One width for the whole platform: what the far side allows on most pieces (the near edge stays put).
        fits = sorted(c[2] if c else 0.0 for c in (osm.clear_track(track_pts, pc) for pc in pieces(width)))
        if fits:
            width = max(1.5, min(width, fits[len(fits) // 4]))
        return [c for c in (osm.clear_track(track_pts, pc) for pc in pieces(width)) if c]

    def run(self):
        self.build_tracks()
        self.build_indexes()
        self.build_platforms()
        self.build_roads()
        self.build_buildings()
        self.build_trees()
        self.build_fences()
        self.build_props()
        self.build_lineside()

    # ---- output

    def format(self):
        f2 = lambda v: f"{v:.2f}"  # noqa: E731
        pts2 = lambda pts: " ".join(f"{f2(p[0])} {f2(p[1])}" for p in pts)  # noqa: E731
        out = [f"# {self.name}: generated by tools/station_gen.py",
               "# Data (c) OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)",
               f"station {ascii_name(self.name).replace(' ', '_') or 'station'}",
               f"origin {self.lat0:.7f} {self.lon0:.7f}"]
        for p0, p1, p2, p3, _ in self.segs:
            out.append("s " + " ".join(f"{p[0]:.3f} {RAIL_HEAD:.2f} {p[1]:.3f}" for p in (p0, p1, p2, p3)))
        for i, s in enumerate(self.segs):
            if s[4]:
                out.append(f"t {i} {s[4].replace(' ', '_')}")
        for a, b in self.joints:
            out.append(f"j {a[0]} {a[1]} {b[0]} {b[1]}")
        for num, c, s, d, _ in self.switches:
            ends = [self.edge_end(x[0], x[1]) for x in (c, s, d)]
            if None not in ends:
                out.append(f"w {num} " + " ".join(f"{e[0]} {e[1]}" for e in ends))
        self.buffers = 0
        for ei, (path, _) in enumerate(self.edges):
            for end, node in ((0, path[0]), (1, path[-1])):
                if self.node_tags.get(node, {}).get("railway") == "buffer_stop" and len(self.adj.get(node, ())) == 1:
                    e = self.edge_end(ei, end)
                    if e:
                        out.append(f"b {e[0]} {e[1]}")
                        self.buffers += 1
        for ei, end in self.stub_ends:
            e = self.edge_end(ei, end)
            if e:
                out.append(f"b {e[0]} {e[1]}")
                self.buffers += 1
        for ex in self.exits:
            ends = [c for c in ex["tracks"] if "seg" in c]
            if ends:
                out.append(f"c {len(ends)} {ex['name'].replace(' ', '_')} " + " ".join(f"{c['seg']} 1" for c in ends))
        cand = [i for i, s in enumerate(self.segs) if s[4] == self.start_track and i not in self.connector_segs]
        cand = cand or [i for i in range(len(self.segs)) if i not in self.connector_segs]
        if cand:
            best = max(cand, key=lambda i: math.dist(self.segs[i][0], self.segs[i][3]))
            out.append(f"start {best} {math.dist(self.segs[best][0], self.segs[best][3]) * 0.5:.2f} 1")
        for (x0, z0), (x1, z1), w in self.platforms:
            out.append(f"p {x0:.2f} {z0:.2f} {x1:.2f} {z1:.2f} {w:.2f}")
        out.append("ground " + pts2(self.ring))
        for width, run in self.roads:
            out.append(f"road {width:g} " + pts2(run))
        for h, ring, roof in self.buildings:
            out.append((f"house {h:g} {roof:g} " if roof > 0 else f"bld {h:g} ") + pts2(ring))
        for v in range(3):
            pts = [p for var, p in self.trees if var == v]
            for i in range(0, len(pts), TREES_PER_LINE):
                out.append(f"tree {v} " + pts2(pts[i:i + TREES_PER_LINE]))
        for density, ring in self.zones:
            out.append(f"veg {density:.1f} " + pts2(ring))
        for kind, run in self.fences:
            out.append(f"fence {kind} " + pts2(run))
        for h, pts in self.wires:
            out.append(f"wire {h:.2f} " + pts2(pts))
        for model, (x, z), yaw in self.props:
            out.append(f"prop {model} {x:.2f} {z:.2f} {yaw:.1f}")
        return "\n".join(out) + "\n"

    def summary(self):
        lines = [f"{self.name}: {len(self.segs)} segments, {len(self.switches)} switches "
                 f"({sum(1 for s in self.switches if s[0])} numbered), {self.buffers} buffer stops, "
                 f"{len(self.platforms)} platform pieces"]
        for ex in self.exits:
            r = min(c.get("radius", math.inf) for c in ex["tracks"])
            rs = "straight" if r > 1e5 else f"radius >= {r:.0f} m"
            lines.append(f"  connector {ex['name']}: {len(ex['tracks'])} track(s) "
                         f"at ({ex['base'][0]:.0f}, {ex['base'][1]:.0f}), transition {rs}")
        lines.append(f"{len(self.buildings)} buildings ({sum(1 for b in self.buildings if b[2] > 0)} with gable roofs, "
                     f"{self.buildings_skipped} skipped), {len(self.roads)} roads, {len(self.trees)} trees, "
                     f"{len(self.zones)} vegetation zones, "
                     f"{len(self.fences)} fences, {len(self.props)} props, {len(self.wires)} wires")
        return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description="OSM area -> 785 station tile (.stn)")
    ap.add_argument("--polygon", help="GeoJSON with the station polygon (tools/station_generator/index.html)")
    ap.add_argument("--origin", nargs=2, type=float, help="lat lon (default: polygon centroid)")
    ap.add_argument("--box", nargs=4, type=float, help="xmin zmin xmax zmax [m] around --origin, instead of --polygon")
    ap.add_argument("--json", nargs="+", help="cached Overpass results (merged), no download")
    ap.add_argument("--cache", help="Overpass cache file (default tools/osm_cache/<name>.json)")
    ap.add_argument("--refresh", action="store_true", help="download again even if the cache exists")
    ap.add_argument("--out", required=True)
    ap.add_argument("--name", help="station name (default: polygon properties.name)")
    ap.add_argument("--start-track", default="1")
    ap.add_argument("--seed", type=int, default=785)
    ap.add_argument("--exit-name", action="append", default=[], metavar="DIR=Name",
                    help="connector name for an exit by compass direction (N, NE, ..), also GeoJSON properties.exits")
    a = ap.parse_args(argv)
    polygon_props = {}

    if a.polygon:
        ring_ll, polygon_props = read_polygon(a.polygon)
        name = a.name or polygon_props.get("name", "") or os.path.splitext(os.path.basename(a.polygon))[0]
        if a.origin:
            lat0, lon0 = a.origin
        else:
            lat_m = sum(p[1] for p in ring_ll) / len(ring_ll)
            k = math.cos(math.radians(lat_m))
            cx, cz = ring_area_centroid([(lon * k, lat) for lon, lat in ring_ll])
            lat0, lon0 = cz, cx / k
    elif a.origin and a.box:
        lat0, lon0 = a.origin
        name = a.name or "station"
        kx = 111320.0 * math.cos(math.radians(lat0))
        x0, z0, x1, z1 = a.box
        ring_ll = [(lon0 + x / kx, lat0 - z / 110540.0) for x, z in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))]
    else:
        raise SystemExit("give --polygon, or --origin with --box")

    if a.json:
        data = osm.load_json(a.json)
    else:
        cache = a.cache or os.path.join(os.path.dirname(os.path.abspath(__file__)), "osm_cache", slug(name) + ".json")
        if os.path.exists(cache) and not a.refresh:
            print("cache:", cache)
            data = osm.load_json([cache])
        else:
            lons = [p[0] for p in ring_ll]
            lats = [p[1] for p in ring_ll]
            dlat = FETCH_MARGIN / 110540.0
            dlon = FETCH_MARGIN / (111320.0 * math.cos(math.radians(lat0)))
            wlat, wlon = dlat * STATION_SEARCH / FETCH_MARGIN, dlon * STATION_SEARCH / FETCH_MARGIN
            q = overpass_query(min(lats) - dlat, min(lons) - dlon, max(lats) + dlat, max(lons) + dlon,
                               min(lats) - wlat, min(lons) - wlon, max(lats) + wlat, max(lons) + wlon)
            raw = fetch(q, MIRRORS)
            os.makedirs(os.path.dirname(cache) or ".", exist_ok=True)
            with open(cache, "w", encoding="utf-8") as f:
                f.write(raw)
            print("saved:", cache)
            data = json.loads(raw)

    exit_names = dict(polygon_props.get("exits", {}))
    for item in a.exit_name:
        k, _, v = item.partition("=")
        exit_names[k.strip().upper()] = v.strip()
    gen = Generator(data, ring_ll, lat0, lon0, name, a.seed, a.start_track, exit_names)
    gen.run()
    text = gen.format()
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(gen.summary())
    print("written:", a.out)
    return gen


if __name__ == "__main__":
    main()
