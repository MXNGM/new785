"""OpenStreetMap -> 785 station track file (.stn).

Takes railway=rail ways and railway=switch nodes (with ref = switch number) inside a box
around a station, builds the track graph and writes cubic segments, joints and switches:

    s <x0> <z0> <x1> <z1> <x2> <z2> <x3> <z3>        segment (Bezier, y = 0), index = order
    j <seg> <end> <seg> <end>                          joint (end: 0 = start, 1 = end)
    w <number> <seg> <end> <seg> <end> <seg> <end>     switch: common, straight, diverging
    t <seg> <track>                                     track number (railway:track_ref)
    p <x0> <z0> <x1> <z1> <width>                       platform piece (centre line, width) [m]
    start <seg> <s> <dir>

World axes: x = east, z = south (north is -Z, as the in-game map), metres from the origin.
Data (c) OpenStreetMap contributors, ODbL. Usage:

    python tools/osm_station.py --json cache.json --out assets/mods/stations/x.stn \
        --origin 50.8084279 19.1209688 --box -250 -1000 480 1450 --name "Czestochowa Osobowa"
(without --json the data is fetched from the Overpass API for the box).
"""

import argparse
import json
import math
import urllib.parse
import urllib.request

MAX_PIECE = 60.0  # longest cubic piece [m]


def fetch(lat0, lon0, box):
    x0, z0, x1, z1 = box
    kx = 111320.0 * math.cos(math.radians(lat0))
    s, n = lat0 - z1 / 110540.0, lat0 - z0 / 110540.0
    w, e = lon0 + x0 / kx, lon0 + x1 / kx
    q = (f'[out:json][timeout:90];(way["railway"="rail"]({s},{w},{n},{e});'
         f'node["railway"="switch"]({s},{w},{n},{e});way["railway"="platform"]({s},{w},{n},{e});'
         f'way["public_transport"="platform"]["train"="yes"]({s},{w},{n},{e}););out body;>;out skel qt;')
    url = "https://overpass-api.de/api/interpreter?" + urllib.parse.urlencode({"data": q})
    req = urllib.request.Request(url, headers={"User-Agent": "TEngine-station-import"})
    with urllib.request.urlopen(req, timeout=120) as r:
        return json.loads(r.read().decode("utf-8"))


def norm(v):
    l = math.hypot(v[0], v[1])
    return (v[0] / l, v[1] / l) if l > 1e-9 else (0.0, 0.0)


def platforms(data, pos, piece=15.0, line_width=4.0):
    """Platform ways -> pieces (p0, p1, width) along their centre line.
    Areas (closed ways): the outline is split at its two farthest vertices into two sides; the centre
    line joins matching points of both sides. Lines: the way itself, line_width wide."""
    out, done = [], set()
    for el in data["elements"]:
        tags = el.get("tags", {})
        if el["type"] != "way" or el["id"] in done:
            continue
        if not (tags.get("railway") == "platform" or
                (tags.get("public_transport") == "platform" and tags.get("train") == "yes")):
            continue
        done.add(el["id"])
        pts = [pos[n] for n in el["nodes"] if n in pos]
        if len(pts) < 2:
            continue

        def resample(poly, n):
            cum = [0.0]
            for u, v in zip(poly, poly[1:]):
                cum.append(cum[-1] + math.dist(u, v))
            res, k = [], 0
            for i in range(n + 1):
                t = cum[-1] * i / n
                while k < len(poly) - 2 and cum[k + 1] < t:
                    k += 1
                f = (t - cum[k]) / max(cum[k + 1] - cum[k], 1e-9)
                res.append((poly[k][0] + (poly[k + 1][0] - poly[k][0]) * f,
                            poly[k][1] + (poly[k + 1][1] - poly[k][1]) * f))
            return res

        closed = el["nodes"][0] == el["nodes"][-1] and len(pts) >= 4
        if closed:
            ring = pts[:-1]
            i, j = max(((i, j) for i in range(len(ring)) for j in range(i + 1, len(ring))),
                       key=lambda ij: math.dist(ring[ij[0]], ring[ij[1]]))
            side_a = ring[i:j + 1]
            side_b = (ring[j:] + ring[:i + 1])[::-1]
            n = max(1, round(math.dist(ring[i], ring[j]) / piece))
            ra, rb = resample(side_a, n), resample(side_b, n)
            centre = [((p[0] + q[0]) / 2, (p[1] + q[1]) / 2) for p, q in zip(ra, rb)]
            widths = [math.dist(p, q) for p, q in zip(ra, rb)]
        else:
            length = sum(math.dist(u, v) for u, v in zip(pts, pts[1:]))
            n = max(1, round(length / piece))
            centre = resample(pts, n)
            widths = [line_width] * len(centre)
        for k in range(len(centre) - 1):
            w = max(2.0, min(15.0, (widths[k] + widths[k + 1]) / 2))
            if math.dist(centre[k], centre[k + 1]) > 0.5:
                out.append((centre[k], centre[k + 1], w))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--json", nargs="+", help="cached Overpass results (merged)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--origin", nargs=2, type=float, required=True)
    ap.add_argument("--box", nargs=4, type=float, required=True, help="xmin zmin xmax zmax [m]")
    ap.add_argument("--name", default="station")
    ap.add_argument("--start-track", default="1")
    a = ap.parse_args()
    lat0, lon0 = a.origin
    if a.json:
        data = {"elements": []}
        for path in a.json:
            data["elements"] += json.load(open(path, encoding="utf-8"))["elements"]
    else:
        data = fetch(lat0, lon0, a.box)

    kx = 111320.0 * math.cos(math.radians(lat0))
    pos, switch_ref = {}, {}
    for el in data["elements"]:
        if el["type"] == "node":
            x, z = (el["lon"] - lon0) * kx, -(el["lat"] - lat0) * 110540.0
            if a.box[0] <= x <= a.box[2] and a.box[1] <= z <= a.box[3]:
                pos[el["id"]] = (x, z)
                tags = el.get("tags", {})
                if tags.get("railway") == "switch":
                    switch_ref[el["id"]] = tags.get("ref", "")

    # Undirected graph of consecutive way nodes (inside the box); edge -> track ref.
    adj, edge_track = {}, {}
    for el in data["elements"]:
        if el["type"] != "way" or el.get("tags", {}).get("railway") != "rail":
            continue
        if el["tags"].get("gauge", "1435") != "1435":
            continue
        track = el["tags"].get("railway:track_ref", "")
        ids = el["nodes"]
        for u, v in zip(ids, ids[1:]):
            if u in pos and v in pos and u != v:
                adj.setdefault(u, set()).add(v)
                adj.setdefault(v, set()).add(u)
                edge_track[frozenset((u, v))] = track

    def through(node, came_from):
        """At a crossing (degree 4) continue on the straightest neighbour."""
        d_in = norm((pos[node][0] - pos[came_from][0], pos[node][1] - pos[came_from][1]))
        best, bd = None, -2.0
        for nb in adj[node]:
            if nb == came_from:
                continue
            d = norm((pos[nb][0] - pos[node][0], pos[nb][1] - pos[node][1]))
            dot = d[0] * d_in[0] + d[1] * d_in[1]
            if dot > bd:
                best, bd = nb, dot
        return best

    # Degree-2 nodes where the way turns back (e.g. through a turntable) end the track there.
    hairpin = set()
    for n, nbs in adj.items():
        if len(nbs) == 2:
            u, v = tuple(nbs)
            a_ = norm((pos[u][0] - pos[n][0], pos[u][1] - pos[n][1]))
            b_ = norm((pos[v][0] - pos[n][0], pos[v][1] - pos[n][1]))
            if a_[0] * b_[0] + a_[1] * b_[1] > math.cos(math.radians(80)):
                hairpin.add(n)

    def is_topo(n):
        deg = len(adj[n])
        return deg in (1, 3) or deg > 4 or n in hairpin

    # Walk edges between topology nodes.
    edges, seen = [], set()
    for start in adj:
        if not is_topo(start):
            continue
        for nb in adj[start]:
            if frozenset((start, nb)) in seen:
                continue
            path, prev, cur = [start], start, nb
            seen.add(frozenset((prev, cur)))
            while not is_topo(cur):
                path.append(cur)
                nxt = through(cur, prev) if len(adj[cur]) == 4 else next(x for x in adj[cur] if x != prev)
                if nxt is None or frozenset((cur, nxt)) in seen:
                    break
                seen.add(frozenset((cur, nxt)))
                prev, cur = cur, nxt
            path.append(cur)
            if len(path) >= 2 and not (path[0] == path[-1] and len(path) < 3):
                track = edge_track.get(frozenset((path[0], path[1])), "")
                edges.append((path, track))

    # Direction leaving a topology node along an edge (averaged over the first ~8 m).
    def leave_dir(path):
        p0 = pos[path[0]]
        acc, l = None, 0.0
        for n in path[1:]:
            p = pos[n]
            l = math.hypot(p[0] - p0[0], p[1] - p0[1])
            acc = (p[0] - p0[0], p[1] - p0[1])
            if l >= 8.0:
                break
        return norm(acc)

    # Per topology node: incident edge ends and tangents (pointing away from the node).
    incident = {}
    for ei, (path, _) in enumerate(edges):
        incident.setdefault(path[0], []).append((ei, 0, leave_dir(path)))
        incident.setdefault(path[-1], []).append((ei, 1, leave_dir(path[::-1])))
    tangent_at = {}  # (edge, end) -> outward unit tangent
    switches = []
    for node, inc in incident.items():
        for ei, end, d in inc:
            tangent_at[(ei, end)] = d
        if len(inc) != 3:
            continue
        # Common = the end most opposite to the other two; straight = branch closest to -common.
        def opp(i):
            return sum(inc[i][2][0] * inc[j][2][0] + inc[i][2][1] * inc[j][2][1] for j in range(3) if j != i)
        c = min(range(3), key=opp)
        br = [i for i in range(3) if i != c]
        dc = inc[c][2]
        s, dv = sorted(br, key=lambda i: inc[i][2][0] * dc[0] + inc[i][2][1] * dc[1])
        # Straight route smooth through the switch: common and straight share one tangent line.
        line = norm((inc[s][2][0] - dc[0], inc[s][2][1] - dc[1]))
        tangent_at[(inc[c][0], inc[c][1])] = (-line[0], -line[1])
        tangent_at[(inc[s][0], inc[s][1])] = line
        # A real turnout leaves tangentially too: the diverging track starts along the same line
        # and curves away inside its first piece.
        tangent_at[(inc[dv][0], inc[dv][1])] = line
        ref = switch_ref.get(node, "")
        num = int(ref) if ref.isdigit() else 0
        switches.append((num, inc[c], inc[s], inc[dv]))

    # Fit every edge with cubic pieces (Hermite through polyline vertices, <= MAX_PIECE long).
    seg_lines, edge_segs = [], []
    for ei, (path, track) in enumerate(edges):
        pts = [pos[n] for n in path]
        tans = []
        for i in range(len(pts)):
            if i == 0:
                t = tangent_at.get((ei, 0))
            elif i == len(pts) - 1:
                t = tangent_at.get((ei, 1))
                t = (-t[0], -t[1]) if t else None
            else:
                t = norm((pts[i + 1][0] - pts[i - 1][0], pts[i + 1][1] - pts[i - 1][1]))
            if not t or t == (0.0, 0.0):
                j = min(i + 1, len(pts) - 1)
                k = max(i - 1, 0)
                t = norm((pts[j][0] - pts[k][0], pts[j][1] - pts[k][1]))
            tans.append(t)
        # Break points: keep vertices so that pieces stay <= MAX_PIECE, drop the rest.
        keep, acc = [0], 0.0
        for i in range(1, len(pts)):
            acc += math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
            if i == len(pts) - 1 or acc + math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) > MAX_PIECE:
                keep.append(i)
                acc = 0.0
        ids = []
        for a_, b_ in zip(keep, keep[1:]):
            p0, p3 = pts[a_], pts[b_]
            chord = sum(math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) for i in range(a_, b_))
            if chord < 0.05:
                continue
            h = chord / 3.0
            t0, t3 = tans[a_], tans[b_]
            p1 = (p0[0] + t0[0] * h, p0[1] + t0[1] * h)
            p2 = (p3[0] - t3[0] * h, p3[1] - t3[1] * h)
            ids.append(len(seg_lines))
            seg_lines.append((p0, p1, p2, p3, track))
        edge_segs.append(ids)

    out = [f"# {a.name}: generated by tools/osm_station.py",
           "# Track data (c) OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)",
           f"station {a.name.replace(' ', '_')}", f"origin {lat0} {lon0}"]
    for p0, p1, p2, p3, _ in seg_lines:
        out.append("s " + " ".join(f"{c:.3f}" for p in (p0, p1, p2, p3) for c in p))
    for i, (*_, track) in enumerate(seg_lines):
        if track:
            out.append(f"t {i} {track.replace(' ', '_')}")
    # Joints inside an edge.
    for ids in edge_segs:
        for u, v in zip(ids, ids[1:]):
            out.append(f"j {u} 1 {v} 0")

    def edge_end(ei, end):
        ids = edge_segs[ei]
        if not ids:
            return None
        return (ids[0], 0) if end == 0 else (ids[-1], 1)

    # Degree-2 topology nodes do not exist; switches:
    for num, c, s, d in switches:
        ends = [edge_end(x[0], x[1]) for x in (c, s, d)]
        if None in ends:
            continue
        out.append(f"w {num} " + " ".join(f"{e[0]} {e[1]}" for e in ends))
    # Start: middle of the longest piece of the start track.
    cand = [i for i, sl in enumerate(seg_lines) if sl[4] == a.start_track]
    if cand:
        best = max(cand, key=lambda i: math.dist(seg_lines[i][0], seg_lines[i][3]))
        out.append(f"start {best} {math.dist(seg_lines[best][0], seg_lines[best][3]) * 0.5:.2f} 1")
    # Platforms only along imported track (others belong to lines outside the station).
    track_pts = {}
    for p0, p1, p2, p3, _ in seg_lines:
        for i in range(41):
            t = i / 40
            u = 1 - t
            q = (u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                 u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1])
            track_pts.setdefault((int(q[0] // 50), int(q[1] // 50)), []).append(q)

    def near_track(c, w):
        cx, cz = int(c[0] // 50), int(c[1] // 50)
        return any(math.dist(c, q) < w / 2 + 15.0 for dx in (-1, 0, 1) for dz in (-1, 0, 1)
                   for q in track_pts.get((cx + dx, cz + dz), []))

    def clear_track(pc, edge=1.75):
        """Trim a piece so both long edges stay `edge` metres from every track centre line."""
        (x0, z0), (x1, z1), w = pc
        dx, dz = x1 - x0, z1 - z0
        L = math.hypot(dx, dz)
        nx, nz = -dz / L, dx / L
        left = right = w / 2
        cx, cz = int((x0 + x1) / 2 // 50), int((z0 + z1) / 2 // 50)
        for ox in (-1, 0, 1):
            for oz in (-1, 0, 1):
                for q in track_pts.get((cx + ox, cz + oz), []):
                    t = ((q[0] - x0) * dx + (q[1] - z0) * dz) / (L * L)
                    if -0.15 <= t <= 1.15:
                        lat = (q[0] - x0) * nx + (q[1] - z0) * nz
                        if lat >= 0:
                            left = min(left, lat - edge)
                        else:
                            right = min(right, -lat - edge)
        if left + right < 1.5:
            return None
        sh = (left - right) / 2
        return ((x0 + nx * sh, z0 + nz * sh), (x1 + nx * sh, z1 + nz * sh), left + right)

    plat = [clear_track(pc) for pc in platforms(data, pos)
            if near_track(((pc[0][0] + pc[1][0]) / 2, (pc[0][1] + pc[1][1]) / 2), pc[2])]
    plat = [pc for pc in plat if pc]
    for (x0, z0), (x1, z1), wdt in plat:
        out.append(f"p {x0:.2f} {z0:.2f} {x1:.2f} {z1:.2f} {wdt:.2f}")
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    nums = sorted(n for n, *_ in switches)
    print(f"{len(edges)} edges, {len(seg_lines)} segments, {len(switches)} switches "
          f"({sum(1 for n in nums if n)} numbered), crossings: "
          f"{sum(1 for n in adj if len(adj[n]) == 4)}")
    print("numbers:", nums)
    print(f"platform pieces: {len(plat)}")


if __name__ == "__main__":
    main()
