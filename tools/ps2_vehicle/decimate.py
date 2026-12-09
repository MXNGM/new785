import heapq
import numpy as np


def _plane(n, p):
    v = np.array([n[0], n[1], n[2], -np.dot(n, p)])
    return np.outer(v, v)


def simplify(pos, uv, tris, ratio, tol):
    """Half-edge-collapse QEM keeping only original vertices. UV seams and open borders may only
    slide along themselves (penalty planes keep their shape)."""
    if len(tris) < 24:
        return list(tris), []
    P = np.asarray(pos, dtype=np.float64)
    n = len(P)
    key = {}
    pid = np.zeros(n, dtype=np.int64)
    for i in range(n):
        k = (round(P[i, 0], 5), round(P[i, 1], 5), round(P[i, 2], 5))
        pid[i] = key.setdefault(k, len(key))
    m = len(key)
    ppos = np.zeros((m, 3))
    ppos[pid] = P
    uk = [(round(float(uv[i][0]), 4), round(float(uv[i][1]), 4)) for i in range(n)]
    pid = list(pid)
    extra = []

    T = [list(t) for t in tris if len({pid[t[0]], pid[t[1]], pid[t[2]]}) == 3]
    alive = [True] * len(T)
    vt = [set() for _ in range(m)]
    for ti, t in enumerate(T):
        for c in t:
            vt[pid[c]].add(ti)

    def fnormal(t):
        a, b, c = (ppos[pid[x]] for x in t)
        nn = np.cross(b - a, c - a)
        l = np.linalg.norm(nn)
        return nn / l if l > 1e-12 else None

    edges = {}
    for ti, t in enumerate(T):
        for k in range(3):
            a, b = t[k], t[(k + 1) % 3]
            e = (min(pid[a], pid[b]), max(pid[a], pid[b]))
            edges.setdefault(e, []).append((ti, a, b))

    Q = [np.zeros((4, 4)) for _ in range(m)]
    for ti, t in enumerate(T):
        nn = fnormal(t)
        if nn is None:
            continue
        q = _plane(nn, ppos[pid[t[0]]])
        for c in t:
            Q[pid[c]] += q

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
                nn = fnormal(T[ti])
                if nn is None:
                    continue
                d = ppos[pid[b]] - ppos[pid[a]]
                pn = np.cross(d, nn)
                l = np.linalg.norm(pn)
                if l > 1e-12:
                    q = _plane(pn / l, ppos[pid[a]]) * 4.0
                    Q[pid[a]] += q
                    Q[pid[b]] += q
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
        return (min(a, b), max(a, b))

    def cost(a, b):
        v = np.append(ppos[b], 1.0)
        return float(v @ Q[a] @ v)

    heap = []
    ver = [0] * m

    def neighbours(a):
        nb = set()
        for ti in vt[a]:
            for c in T[ti]:
                if pid[c] != a:
                    nb.add(pid[c])
        return nb

    def push_vertex(a):
        if locked[a]:
            return
        for b in neighbours(a):
            if border[a] and (bcount[a] != 2 or not bedge.get(ekey(a, b))):
                continue
            heapq.heappush(heap, (cost(a, b), ver[a], a, b))

    for a in range(m):
        push_vertex(a)

    target = max(8, int(len(T) * ratio))
    count = len(T)
    removed = [False] * m

    while heap and count > target:
        c, vv, a, b = heapq.heappop(heap)
        if removed[a] or removed[b] or vv != ver[a]:
            continue
        if c > tol * tol:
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
        for ti in vt[a]:
            if ti in shared:
                continue
            t = T[ti]
            p0 = [ppos[pid[x]] for x in t]
            p1 = [ppos[b] if pid[x] == a else ppos[pid[x]] for x in t]
            n0 = np.cross(p0[1] - p0[0], p0[2] - p0[0])
            n1 = np.cross(p1[1] - p1[0], p1[2] - p1[0])
            l0, l1 = np.linalg.norm(n0), np.linalg.norm(n1)
            if l1 < 1e-12 or (l0 > 1e-12 and np.dot(n0, n1) / (l0 * l1) < 0.5):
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
        Q[b] = Q[b] + Q[a]
        for x in nb | na | {b}:
            if x == a or removed[x]:
                continue
            ver[x] += 1
            push_vertex(x)
    return [tuple(T[i]) for i in range(len(T)) if alive[i]], extra


def _extrap(t, k, b, brep, ppos, pid, uk, extra, n):
    a_c, x_c, y_c = t[k], t[(k + 1) % 3], t[(k + 2) % 3]
    pa, px, py = ppos[pid[a_c]], ppos[pid[x_c]], ppos[pid[y_c]]
    ua, ux, uy = (np.array(_uvf(c, uk, extra, n)) for c in (a_c, x_c, y_c))
    e1, e2, d = px - pa, py - pa, ppos[b] - pa
    g = np.array([[e1 @ e1, e1 @ e2], [e1 @ e2, e2 @ e2]])
    try:
        s, w = np.linalg.solve(g, np.array([d @ e1, d @ e2]))
    except np.linalg.LinAlgError:
        s, w = 0.0, 0.0
    nu = ua + s * (ux - ua) + w * (uy - ua)
    src = brep if brep < n else extra[brep - n][0]
    extra.append((src, (float(nu[0]), float(nu[1]))))
    idx = n + len(extra) - 1
    pid.append(b)
    uk.append((round(float(nu[0]), 4), round(float(nu[1]), 4)))
    return idx


def _uvf(c, uk, extra, n):
    return uk[c]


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
