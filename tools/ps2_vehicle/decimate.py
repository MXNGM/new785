import heapq
import math

import numpy as np


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _len(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def _plane(n, p, w=1.0):
    a, b, c = n
    d = -(a * p[0] + b * p[1] + c * p[2])
    return [w * a * a, w * a * b, w * a * c, w * a * d, w * b * b, w * b * c, w * b * d, w * c * c, w * c * d, w * d * d]


def _qadd(q, r):
    for i in range(10):
        q[i] += r[i]


def simplify(pos, uv, tris, ratio, tol):
    """Half-edge-collapse QEM keeping only original vertices. UV seams and open borders may only
    slide along themselves (penalty planes keep their shape)."""
    if len(tris) < 24:
        return list(tris), []
    P = np.asarray(pos, dtype=np.float64)
    n = len(P)
    _, first, inv = np.unique(np.round(P, 5), axis=0, return_index=True, return_inverse=True)
    order = np.argsort(first)
    rank = np.empty_like(order)
    rank[order] = np.arange(len(order))
    pid = [int(x) for x in rank[inv.reshape(-1)]]
    m = len(order)
    ppos = [tuple(float(c) for c in P[first[order[i]]]) for i in range(m)]
    U = np.round(np.asarray(uv, dtype=np.float64)[:, :2], 4)
    uk = [(float(a), float(b)) for a, b in U]
    extra = []

    T = [list(t) for t in tris if len({pid[t[0]], pid[t[1]], pid[t[2]]}) == 3]
    alive = [True] * len(T)
    vt = [set() for _ in range(m)]
    for ti, t in enumerate(T):
        for c in t:
            vt[pid[c]].add(ti)

    def fnormal(t):
        a, b, c = ppos[pid[t[0]]], ppos[pid[t[1]]], ppos[pid[t[2]]]
        nn = _cross(_sub(b, a), _sub(c, a))
        l = _len(nn)
        return (nn[0] / l, nn[1] / l, nn[2] / l) if l > 1e-12 else None

    edges = {}
    for ti, t in enumerate(T):
        for k in range(3):
            a, b = t[k], t[(k + 1) % 3]
            pa, pb = pid[a], pid[b]
            e = (pa, pb) if pa < pb else (pb, pa)
            edges.setdefault(e, []).append((ti, a, b))

    Q = [[0.0] * 10 for _ in range(m)]
    fns = [fnormal(t) for t in T]
    for ti, t in enumerate(T):
        nn = fns[ti]
        if nn is None:
            continue
        q = _plane(nn, ppos[pid[t[0]]])
        for c in t:
            _qadd(Q[pid[c]], q)

    locked = [False] * m
    border = [False] * m
    special = {}
    for e, lst in edges.items():
        if len(lst) > 2:
            locked[e[0]] = locked[e[1]] = True
            continue
        is_seam = False
        if len(lst) == 2:
            (t0, a0, b0), (t1, a1, b1) = lst
            u0 = {pid[a0]: uk[a0], pid[b0]: uk[b0]}
            u1 = {pid[a1]: uk[a1], pid[b1]: uk[b1]}
            is_seam = u0 != u1
        if len(lst) == 1 or is_seam:
            special[e] = True
            for (ti, a, b) in lst:
                nn = fns[ti]
                if nn is None:
                    continue
                pn = _cross(_sub(ppos[pid[b]], ppos[pid[a]]), nn)
                l = _len(pn)
                if l > 1e-12:
                    q = _plane((pn[0] / l, pn[1] / l, pn[2] / l), ppos[pid[a]], 4.0)
                    _qadd(Q[pid[a]], q)
                    _qadd(Q[pid[b]], q)
            if len(lst) == 1:
                border[e[0]] = border[e[1]] = True
    nspecial = [0] * m
    bcount = [0] * m
    bedge = {}
    for e, lst in edges.items():
        if len(lst) == 1:
            bedge[e] = True
            bcount[e[0]] += 1
            bcount[e[1]] += 1
    for e in special:
        nspecial[e[0]] += 1
        nspecial[e[1]] += 1

    def ekey(a, b):
        return (a, b) if a < b else (b, a)

    def cost(a, b):
        q = Q[a]
        x, y, z = ppos[b]
        return (q[0] * x * x + 2 * q[1] * x * y + 2 * q[2] * x * z + 2 * q[3] * x + q[4] * y * y
                + 2 * q[5] * y * z + 2 * q[6] * y + q[7] * z * z + 2 * q[8] * z + q[9])

    heap = []
    ver = [0] * m

    def neighbours(a):
        nb = set()
        for ti in vt[a]:
            for c in T[ti]:
                pc = pid[c]
                if pc != a:
                    nb.add(pc)
        return nb

    def push_vertex(a):
        if locked[a]:
            return
        va = ver[a]
        for b in neighbours(a):
            if border[a] and (bcount[a] != 2 or not bedge.get(ekey(a, b))):
                continue
            heapq.heappush(heap, (cost(a, b), va, a, b))

    for a in range(m):
        push_vertex(a)

    target = max(8, int(len(T) * ratio))
    count = len(T)
    removed = [False] * m
    tol2 = tol * tol

    while heap and count > target:
        c, vv, a, b = heapq.heappop(heap)
        if removed[a] or removed[b] or vv != ver[a]:
            continue
        if c > tol2:
            break
        shared = [ti for ti in vt[a] if any(pid[x] == b for x in T[ti])]
        if not shared:
            continue
        bmap = {}
        for ti in shared:
            ca = next(x for x in T[ti] if pid[x] == a)
            cb = next(x for x in T[ti] if pid[x] == b)
            bmap[uk[ca]] = cb
        brep = next(iter(bmap.values()))
        na, nb = neighbours(a), neighbours(b)
        if len((na & nb) - {a, b}) != len(shared):
            continue
        ok = True
        pb = ppos[b]
        sset = set(shared)
        for ti in vt[a]:
            if ti in sset:
                continue
            t = T[ti]
            p0 = [ppos[pid[x]] for x in t]
            p1 = [pb if pid[x] == a else ppos[pid[x]] for x in t]
            n0 = _cross(_sub(p0[1], p0[0]), _sub(p0[2], p0[0]))
            n1 = _cross(_sub(p1[1], p1[0]), _sub(p1[2], p1[0]))
            l0, l1 = _len(n0), _len(n1)
            if l1 < 1e-12 or (l0 > 1e-12 and _dot(n0, n1) / (l0 * l1) < 0.5):
                ok = False
                break
        if not ok:
            continue
        for ti in shared:
            alive[ti] = False
            for x in T[ti]:
                vt[pid[x]].discard(ti)
            count -= 1
        for e in [ekey(a, x) for x in na]:
            if special.pop(e, None):
                nspecial[e[0]] -= 1
                nspecial[e[1]] -= 1
        for ti in list(vt[a]):
            t = T[ti]
            for k in range(3):
                if pid[t[k]] == a:
                    kk = uk[t[k]]
                    if kk not in bmap:
                        bmap[kk] = _extrap(t, k, b, brep, ppos, pid, uk, extra, n)
                    t[k] = bmap[kk]
            vt[b].add(ti)
        vt[a].clear()
        removed[a] = True
        _rebuild_special(b, T, vt, pid, uk, special, nspecial, ekey)
        _qadd(Q[b], Q[a])
        for x in nb | na | {b}:
            if x == a or removed[x]:
                continue
            ver[x] += 1
            push_vertex(x)
    return [tuple(T[i]) for i in range(len(T)) if alive[i]], extra


def _extrap(t, k, b, brep, ppos, pid, uk, extra, n):
    a_c, x_c, y_c = t[k], t[(k + 1) % 3], t[(k + 2) % 3]
    pa, px, py = ppos[pid[a_c]], ppos[pid[x_c]], ppos[pid[y_c]]
    ua, ux, uy = uk[a_c], uk[x_c], uk[y_c]
    e1, e2, d = _sub(px, pa), _sub(py, pa), _sub(ppos[b], pa)
    g11, g12, g22 = _dot(e1, e1), _dot(e1, e2), _dot(e2, e2)
    r1, r2 = _dot(d, e1), _dot(d, e2)
    det = g11 * g22 - g12 * g12
    if abs(det) > 1e-18:
        s = (r1 * g22 - r2 * g12) / det
        w = (g11 * r2 - g12 * r1) / det
    else:
        s = w = 0.0
    nu = (ua[0] + s * (ux[0] - ua[0]) + w * (uy[0] - ua[0]), ua[1] + s * (ux[1] - ua[1]) + w * (uy[1] - ua[1]))
    src = brep if brep < n else extra[brep - n][0]
    extra.append((src, nu))
    idx = n + len(extra) - 1
    pid.append(b)
    uk.append((round(nu[0], 4), round(nu[1], 4)))
    return idx


def _rebuild_special(b, T, vt, pid, uk, special, nspecial, ekey):
    loc = {}
    for ti in vt[b]:
        t = T[ti]
        for k in range(3):
            x, y = t[k], t[(k + 1) % 3]
            if b in (pid[x], pid[y]):
                loc.setdefault(ekey(pid[x], pid[y]), []).append((x, y))
    for e, lst in loc.items():
        if len(lst) == 1:
            s = True
        elif len(lst) == 2:
            (a0, b0), (a1, b1) = lst
            s = {pid[a0]: uk[a0], pid[b0]: uk[b0]} != {pid[a1]: uk[a1], pid[b1]: uk[b1]}
        else:
            s = True
        old = special.get(e, False)
        if s and not old:
            special[e] = True
            nspecial[e[0]] += 1
            nspecial[e[1]] += 1
        elif old and not s:
            del special[e]
            nspecial[e[0]] -= 1
            nspecial[e[1]] -= 1
