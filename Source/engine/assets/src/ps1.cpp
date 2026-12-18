#include "te/assets/ps1.hpp"

#include "te/assets/model785.hpp"

#include <algorithm>
#include <iterator>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <queue>
#include <unordered_map>
#include <utility>

namespace te::assets {

namespace {

using dvec3 = glm::dvec3;

struct Q10 {
    double v[10]{};
    void add(const Q10& o) {
        for (int i = 0; i < 10; ++i) v[i] += o.v[i];
    }
};

Q10 plane(const dvec3& n, const dvec3& p, double w) {
    const double a = n.x, b = n.y, c = n.z;
    const double d = -(a * p.x + b * p.y + c * p.z);
    Q10 q;
    const double t[10] = {a * a, a * b, a * c, a * d, b * b, b * c, b * d, c * c, c * d, d * d};
    for (int i = 0; i < 10; ++i) q.v[i] = w * t[i];
    return q;
}

u64 edgeKey(int a, int b) {
    if (a > b) std::swap(a, b);
    return (static_cast<u64>(static_cast<u32>(a)) << 32) | static_cast<u32>(b);
}

i64 quant(double x, double scale) {
    return static_cast<i64>(std::nearbyint(x * scale));
}

struct PosKey {
    i64 x, y, z;
    bool operator==(const PosKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};
struct PosHash {
    usize operator()(const PosKey& k) const noexcept {
        u64 h = static_cast<u64>(k.x) * 0x9E3779B97F4A7C15ull;
        h ^= (static_cast<u64>(k.y) + 0x7F4A7C15ull + (h << 6) + (h >> 2));
        h ^= (static_cast<u64>(k.z) + 0x9E3779B9ull + (h << 6) + (h >> 2));
        return static_cast<usize>(h);
    }
};

struct UvKey {
    i64 u, v;
    bool operator==(const UvKey& o) const noexcept { return u == o.u && v == o.v; }
};

struct EdgeUse {
    int tri, a, b;
};

struct Extra {
    int src;
    glm::vec2 uv;
};

struct Simplifier {
    std::vector<dvec3> ppos;
    std::vector<int> pid;
    std::vector<UvKey> uk;
    std::vector<std::array<int, 3>> T;
    std::vector<char> alive;
    std::vector<std::vector<int>> vt;
    std::vector<Q10> Q;
    std::vector<char> locked, border, removed;
    std::vector<int> bcount, ver;
    std::unordered_map<u64, char> bedge;
    std::vector<Extra> extra;
    int n = 0;

    struct Cand {
        double cost;
        int ver, a, b;
        bool operator>(const Cand& o) const noexcept { return cost > o.cost; }
    };
    std::priority_queue<Cand, std::vector<Cand>, std::greater<>> heap;

    double cost(int a, int b) const {
        const Q10& q = Q[a];
        const dvec3& p = ppos[b];
        return q.v[0] * p.x * p.x + 2 * q.v[1] * p.x * p.y + 2 * q.v[2] * p.x * p.z + 2 * q.v[3] * p.x + q.v[4] * p.y * p.y +
               2 * q.v[5] * p.y * p.z + 2 * q.v[6] * p.y + q.v[7] * p.z * p.z + 2 * q.v[8] * p.z + q.v[9];
    }

    void neighbours(int a, std::vector<int>& out) const {
        out.clear();
        for (int ti : vt[a]) {
            for (int c : T[ti]) {
                const int pc = pid[c];
                if (pc != a) out.push_back(pc);
            }
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
    }

    void pushVertex(int a) {
        if (locked[a]) return;
        std::vector<int> nb;
        neighbours(a, nb);
        for (int b : nb) {
            if (border[a]) {
                const auto it = bedge.find(edgeKey(a, b));
                if (bcount[a] != 2 || it == bedge.end()) continue;
            }
            heap.push({cost(a, b), ver[a], a, b});
        }
    }

    dvec3 faceNormal(const std::array<int, 3>& t, bool& ok) const {
        const dvec3 a = ppos[pid[t[0]]], b = ppos[pid[t[1]]], c = ppos[pid[t[2]]];
        const dvec3 nn = glm::cross(b - a, c - a);
        const double l = glm::length(nn);
        ok = l > 1e-12;
        return ok ? nn / l : dvec3(0);
    }

    int extrapolate(const std::array<int, 3>& t, int k, int b, int brep) {
        const int aC = t[k], xC = t[(k + 1) % 3], yC = t[(k + 2) % 3];
        const dvec3 pa = ppos[pid[aC]], px = ppos[pid[xC]], py = ppos[pid[yC]];
        const UvKey ua = uk[aC], ux = uk[xC], uy = uk[yC];
        const dvec3 e1 = px - pa, e2 = py - pa, d = ppos[b] - pa;
        const double g11 = glm::dot(e1, e1), g12 = glm::dot(e1, e2), g22 = glm::dot(e2, e2);
        const double r1 = glm::dot(d, e1), r2 = glm::dot(d, e2);
        const double det = g11 * g22 - g12 * g12;
        double s = 0.0, w = 0.0;
        if (std::abs(det) > 1e-18) {
            s = (r1 * g22 - r2 * g12) / det;
            w = (g11 * r2 - g12 * r1) / det;
        }
        const double uaU = ua.u / 1e4, uaV = ua.v / 1e4, uxU = ux.u / 1e4, uxV = ux.v / 1e4, uyU = uy.u / 1e4, uyV = uy.v / 1e4;
        const double nu = uaU + s * (uxU - uaU) + w * (uyU - uaU);
        const double nv = uaV + s * (uxV - uaV) + w * (uyV - uaV);
        const int src = brep < n ? brep : extra[static_cast<usize>(brep - n)].src;
        extra.push_back({src, glm::vec2(static_cast<float>(nu), static_cast<float>(nv))});
        const int idx = n + static_cast<int>(extra.size()) - 1;
        pid.push_back(b);
        uk.push_back({quant(nu, 1e4), quant(nv, 1e4)});
        return idx;
    }

    void run(const MeshData& mesh, float ratio, float tol) {
        const usize nv = mesh.vertices.size();
        n = static_cast<int>(nv);
        std::unordered_map<PosKey, int, PosHash> classOf;
        classOf.reserve(nv * 2);
        pid.resize(nv);
        for (usize i = 0; i < nv; ++i) {
            const glm::vec3& p = mesh.vertices[i].position;
            const PosKey k{quant(p.x, 1e5), quant(p.y, 1e5), quant(p.z, 1e5)};
            const auto [it, fresh] = classOf.try_emplace(k, static_cast<int>(ppos.size()));
            if (fresh) ppos.push_back(dvec3(p));
            pid[i] = it->second;
        }
        const int m = static_cast<int>(ppos.size());
        uk.resize(nv);
        for (usize i = 0; i < nv; ++i) uk[i] = {quant(mesh.vertices[i].uv.x, 1e4), quant(mesh.vertices[i].uv.y, 1e4)};

        for (usize i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const int a = static_cast<int>(mesh.indices[i]), b = static_cast<int>(mesh.indices[i + 1]), c = static_cast<int>(mesh.indices[i + 2]);
            if (pid[a] == pid[b] || pid[b] == pid[c] || pid[a] == pid[c]) continue;
            T.push_back({a, b, c});
        }
        const int tcount = static_cast<int>(T.size());
        alive.assign(static_cast<usize>(tcount), 1);
        vt.assign(static_cast<usize>(m), {});
        for (int ti = 0; ti < tcount; ++ti) {
            for (int c : T[static_cast<usize>(ti)]) vt[pid[c]].push_back(ti);
        }
        std::unordered_map<u64, std::vector<EdgeUse>> edges;
        edges.reserve(static_cast<usize>(tcount) * 2);
        for (int ti = 0; ti < tcount; ++ti) {
            for (int k = 0; k < 3; ++k) {
                const int a = T[static_cast<usize>(ti)][k], b = T[static_cast<usize>(ti)][(k + 1) % 3];
                edges[edgeKey(pid[a], pid[b])].push_back({ti, a, b});
            }
        }
        Q.assign(static_cast<usize>(m), {});
        std::vector<char> fok(static_cast<usize>(tcount));
        std::vector<dvec3> fns(static_cast<usize>(tcount));
        for (int ti = 0; ti < tcount; ++ti) {
            bool ok = false;
            fns[ti] = faceNormal(T[ti], ok);
            fok[ti] = ok;
            if (!ok) continue;
            const Q10 q = plane(fns[ti], ppos[pid[T[ti][0]]], 1.0);
            for (int c : T[ti]) Q[pid[c]].add(q);
        }
        locked.assign(static_cast<usize>(m), 0);
        border.assign(static_cast<usize>(m), 0);
        removed.assign(static_cast<usize>(m), 0);
        bcount.assign(static_cast<usize>(m), 0);
        ver.assign(static_cast<usize>(m), 0);
        for (auto& [key, lst] : edges) {
            const int e0 = static_cast<int>(key >> 32), e1 = static_cast<int>(key & 0xffffffffu);
            if (lst.size() > 2) {
                locked[e0] = locked[e1] = 1;
                continue;
            }
            bool seam = false;
            if (lst.size() == 2) {
                const EdgeUse &x = lst[0], &y = lst[1];
                const int pxa = pid[x.a], pxb = pid[x.b];
                const UvKey uxa = uk[x.a], uxb = uk[x.b];
                UvKey uya{}, uyb{};
                if (pid[y.a] == pxa) {
                    uya = uk[y.a];
                    uyb = uk[y.b];
                } else {
                    uya = uk[y.b];
                    uyb = uk[y.a];
                }
                (void)pxb;
                seam = !(uxa == uya && uxb == uyb);
            }
            if (lst.size() == 1 || seam) {
                for (const EdgeUse& u : lst) {
                    if (!fok[u.tri]) continue;
                    const dvec3 pn = glm::cross(ppos[pid[u.b]] - ppos[pid[u.a]], fns[u.tri]);
                    const double l = glm::length(pn);
                    if (l > 1e-12) {
                        const Q10 q = plane(pn / l, ppos[pid[u.a]], 4.0);
                        Q[pid[u.a]].add(q);
                        Q[pid[u.b]].add(q);
                    }
                }
                if (lst.size() == 1) {
                    border[e0] = border[e1] = 1;
                    bedge[key] = 1;
                    ++bcount[e0];
                    ++bcount[e1];
                }
            }
        }
        for (int a = 0; a < m; ++a) pushVertex(a);

        const int target = std::max(8, static_cast<int>(static_cast<double>(T.size()) * ratio));
        int count = tcount;
        const double tol2 = static_cast<double>(tol) * static_cast<double>(tol);
        std::vector<int> na, nb, shared, inter;
        std::vector<std::pair<UvKey, int>> bmap;
        auto bmapFind = [&](const UvKey& k) -> std::pair<UvKey, int>* {
            for (auto& e : bmap) {
                if (e.first == k) return &e;
            }
            return nullptr;
        };

        while (!heap.empty() && count > target) {
            const Cand cand = heap.top();
            heap.pop();
            const int a = cand.a, b = cand.b;
            if (removed[a] || removed[b] || cand.ver != ver[a]) continue;
            if (cand.cost > tol2) break;
            shared.clear();
            for (int ti : vt[a]) {
                for (int x : T[ti]) {
                    if (pid[x] == b) {
                        shared.push_back(ti);
                        break;
                    }
                }
            }
            if (shared.empty()) continue;
            bmap.clear();
            for (int ti : shared) {
                int ca = -1, cb = -1;
                for (int x : T[ti]) {
                    if (pid[x] == a && ca < 0) ca = x;
                    if (pid[x] == b && cb < 0) cb = x;
                }
                if (auto* e = bmapFind(uk[ca])) e->second = cb;
                else bmap.push_back({uk[ca], cb});
            }
            const int brep = bmap.front().second;
            neighbours(a, na);
            neighbours(b, nb);
            inter.clear();
            std::set_intersection(na.begin(), na.end(), nb.begin(), nb.end(), std::back_inserter(inter));
            int common = 0;
            for (int x : inter) {
                if (x != a && x != b) ++common;
            }
            if (common != static_cast<int>(shared.size())) continue;
            bool ok = true;
            const dvec3 pb = ppos[b];
            for (int ti : vt[a]) {
                if (std::find(shared.begin(), shared.end(), ti) != shared.end()) continue;
                const auto& t = T[ti];
                dvec3 p0[3], p1[3];
                for (int k = 0; k < 3; ++k) {
                    p0[k] = ppos[pid[t[k]]];
                    p1[k] = pid[t[k]] == a ? pb : p0[k];
                }
                const dvec3 n0 = glm::cross(p0[1] - p0[0], p0[2] - p0[0]);
                const dvec3 n1 = glm::cross(p1[1] - p1[0], p1[2] - p1[0]);
                const double l0 = glm::length(n0), l1 = glm::length(n1);
                if (l1 < 1e-12 || (l0 > 1e-12 && glm::dot(n0, n1) / (l0 * l1) < 0.5)) {
                    ok = false;
                    break;
                }
            }
            if (!ok) continue;
            for (int ti : shared) {
                alive[ti] = 0;
                for (int x : T[ti]) {
                    auto& v = vt[pid[x]];
                    v.erase(std::remove(v.begin(), v.end(), ti), v.end());
                }
                --count;
            }
            const std::vector<int> aTris = vt[a];
            for (int ti : aTris) {
                for (int k = 0; k < 3; ++k) {
                    if (pid[T[ti][k]] != a) continue;
                    const UvKey kk = uk[T[ti][k]];
                    auto* e = bmapFind(kk);
                    if (!e) {
                        const int idx = extrapolate(T[ti], k, b, brep);
                        bmap.push_back({kk, idx});
                        e = &bmap.back();
                    }
                    T[ti][k] = e->second;
                }
                vt[b].push_back(ti);
            }
            vt[a].clear();
            removed[a] = 1;
            Q[b].add(Q[a]);
            std::vector<int> touch;
            touch.reserve(na.size() + nb.size() + 1);
            touch.insert(touch.end(), nb.begin(), nb.end());
            touch.insert(touch.end(), na.begin(), na.end());
            touch.push_back(b);
            std::sort(touch.begin(), touch.end());
            touch.erase(std::unique(touch.begin(), touch.end()), touch.end());
            for (int x : touch) {
                if (x == a || removed[x]) continue;
                ++ver[x];
                pushVertex(x);
            }
        }
    }
};

float extentOf(const MeshData& mesh) {
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const MeshVertex& v : mesh.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    const glm::vec3 d = hi - lo;
    return std::max({d.x, d.y, d.z});
}

} // namespace

bool ps1Decimate(MeshData& mesh, u8 group, const Ps1Options& o) {
    const float ratio = group == kCab ? o.cabRatio : group == kInterior ? o.intRatio : o.extRatio;
    const float tol = group == kCab ? o.cabTol : group == kInterior ? o.intTol : o.extTol;
    const usize tris = mesh.indices.size() / 3;
    if (tris < 40 || ratio >= 1.f) return false;
    const float size = extentOf(mesh);
    if (size > o.keepSize && static_cast<float>(tris) / size < 50.f) return false;
    if (tris < 24) return false;

    Simplifier s;
    s.run(mesh, ratio, tol);

    std::vector<std::array<int, 3>> out;
    for (usize i = 0; i < s.T.size(); ++i) {
        if (s.alive[i]) out.push_back(s.T[i]);
    }
    if (out.empty()) return false;

    const int n = s.n;
    auto srcOf = [&](int v) { return v < n ? v : s.extra[static_cast<usize>(v - n)].src; };
    auto posOf = [&](int v) { return mesh.vertices[static_cast<usize>(srcOf(v))].position; };

    const usize corners = out.size() * 3;
    std::vector<glm::vec3> fn(out.size());
    for (usize ti = 0; ti < out.size(); ++ti) {
        const glm::dvec3 a(posOf(out[ti][0])), b(posOf(out[ti][1])), c(posOf(out[ti][2]));
        glm::dvec3 nn = glm::cross(b - a, c - a);
        const double l = glm::length(nn);
        fn[ti] = l > 1e-12 ? glm::vec3(nn / l) : glm::vec3(0.f, 1.f, 0.f);
    }
    std::unordered_map<PosKey, std::vector<u32>, PosHash> groups;
    groups.reserve(corners);
    for (usize c = 0; c < corners; ++c) {
        const glm::vec3 p = posOf(out[c / 3][c % 3]);
        groups[PosKey{quant(p.x, 1e5), quant(p.y, 1e5), quant(p.z, 1e5)}].push_back(static_cast<u32>(c));
    }
    constexpr float kCrease = 0.6427876f;
    std::vector<glm::vec3> cn(corners);
    for (auto& [key, g] : groups) {
        for (u32 ci : g) {
            const glm::vec3 gi = fn[ci / 3];
            glm::vec3 acc(0.f);
            for (u32 cj : g) {
                const glm::vec3 gj = fn[cj / 3];
                if (glm::dot(gi, gj) >= kCrease) acc += gj;
            }
            const float al = glm::length(acc);
            cn[ci] = al > 1e-12f ? acc / al : gi;
        }
    }

    struct VKey {
        int v;
        i32 nx, ny, nz;
        bool operator==(const VKey& k) const noexcept { return v == k.v && nx == k.nx && ny == k.ny && nz == k.nz; }
    };
    struct VHash {
        usize operator()(const VKey& k) const noexcept {
            u64 h = static_cast<u64>(k.v) * 0x9E3779B97F4A7C15ull;
            h ^= static_cast<u64>(static_cast<u32>(k.nx)) + 0x7F4A7C15ull + (h << 6) + (h >> 2);
            h ^= static_cast<u64>(static_cast<u32>(k.ny)) + 0x9E3779B9ull + (h << 6) + (h >> 2);
            h ^= static_cast<u64>(static_cast<u32>(k.nz)) + 0x85EBCA6Bull + (h << 6) + (h >> 2);
            return static_cast<usize>(h);
        }
    };
    std::unordered_map<VKey, u32, VHash> remap;
    MeshData result;
    result.indices.reserve(corners);
    for (usize c = 0; c < corners; ++c) {
        const int v = out[c / 3][c % 3];
        const glm::vec3 nrm = cn[c];
        const VKey key{v, static_cast<i32>(std::nearbyint(nrm.x * 1000.f)), static_cast<i32>(std::nearbyint(nrm.y * 1000.f)),
                       static_cast<i32>(std::nearbyint(nrm.z * 1000.f))};
        const auto [it, fresh] = remap.try_emplace(key, static_cast<u32>(result.vertices.size()));
        if (fresh) {
            MeshVertex mv = mesh.vertices[static_cast<usize>(srcOf(v))];
            if (v >= n) mv.uv = s.extra[static_cast<usize>(v - n)].uv;
            mv.normal = glm::vec3(key.nx, key.ny, key.nz) / 1000.f;
            const float l = glm::length(mv.normal);
            if (l > 1e-6f) mv.normal /= l;
            result.vertices.push_back(mv);
        }
        result.indices.push_back(it->second);
    }
    mesh = std::move(result);
    return true;
}

namespace {

u32 pow2Floor(u32 x) {
    u32 p = 1;
    while (p * 2 <= x) p *= 2;
    return p;
}

double lanczos(double x) {
    if (x == 0.0) return 1.0;
    if (std::abs(x) >= 3.0) return 0.0;
    const double px = 3.14159265358979323846 * x;
    return 3.0 * std::sin(px) * std::sin(px / 3.0) / (px * px);
}

struct Taps {
    std::vector<int> first, count;
    std::vector<float> w;
    int stride = 0;
};

Taps makeTaps(int inSize, int outSize) {
    Taps t;
    const double scale = static_cast<double>(inSize) / outSize;
    const double filterScale = std::max(1.0, scale);
    const double support = 3.0 * filterScale;
    t.stride = static_cast<int>(std::ceil(support)) * 2 + 1;
    t.first.resize(static_cast<usize>(outSize));
    t.count.resize(static_cast<usize>(outSize));
    t.w.assign(static_cast<usize>(outSize) * static_cast<usize>(t.stride), 0.f);
    for (int o = 0; o < outSize; ++o) {
        const double center = (o + 0.5) * scale;
        const int lo = std::max(0, static_cast<int>(std::floor(center - support + 0.5)));
        const int hi = std::min(inSize, static_cast<int>(std::floor(center + support + 0.5)));
        double sum = 0.0;
        float* w = &t.w[static_cast<usize>(o) * static_cast<usize>(t.stride)];
        for (int i = lo; i < hi && i - lo < t.stride; ++i) {
            const double v = lanczos((i + 0.5 - center) / filterScale);
            w[i - lo] = static_cast<float>(v);
            sum += v;
        }
        t.first[static_cast<usize>(o)] = lo;
        t.count[static_cast<usize>(o)] = std::min(hi - lo, t.stride);
        if (sum != 0.0) {
            for (int i = 0; i < t.count[static_cast<usize>(o)]; ++i) w[i] = static_cast<float>(w[i] / sum);
        }
    }
    return t;
}

std::vector<float> boxReduceU8(const std::vector<u8>& src, int w, int h, int fx, int fy, int& ow, int& oh) {
    ow = w / fx;
    oh = h / fy;
    std::vector<float> out(static_cast<usize>(ow) * static_cast<usize>(oh) * 4, 0.f);
    const float inv = 1.f / static_cast<float>(fx * fy);
    for (int y = 0; y < oh; ++y) {
        for (int x = 0; x < ow; ++x) {
            u32 accA = 0;
            u64 acc[3] = {0, 0, 0};
            for (int j = 0; j < fy; ++j) {
                const u8* row = &src[(static_cast<usize>(y * fy + j) * static_cast<usize>(w) + static_cast<usize>(x * fx)) * 4];
                for (int i = 0; i < fx; ++i) {
                    const u32 a = row[i * 4 + 3];
                    accA += a;
                    acc[0] += row[i * 4 + 0] * a;
                    acc[1] += row[i * 4 + 1] * a;
                    acc[2] += row[i * 4 + 2] * a;
                }
            }
            float* o = &out[(static_cast<usize>(y) * static_cast<usize>(ow) + static_cast<usize>(x)) * 4];
            for (int c = 0; c < 3; ++c) o[c] = static_cast<float>(acc[c]) * inv / 255.f;
            o[3] = static_cast<float>(accA) * inv;
        }
    }
    return out;
}

std::vector<float> resample(const std::vector<float>& src, int w, int h, int tw, int th) {
    const Taps tx = makeTaps(w, tw), ty = makeTaps(h, th);
    std::vector<float> mid(static_cast<usize>(tw) * static_cast<usize>(h) * 4, 0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < tw; ++x) {
            const float* wt = &tx.w[static_cast<usize>(x) * static_cast<usize>(tx.stride)];
            const float* row = &src[static_cast<usize>(y) * static_cast<usize>(w) * 4];
            float acc[4] = {0, 0, 0, 0};
            for (int i = 0; i < tx.count[static_cast<usize>(x)]; ++i) {
                const float* px = row + static_cast<usize>(tx.first[static_cast<usize>(x)] + i) * 4;
                for (int c = 0; c < 4; ++c) acc[c] += wt[i] * px[c];
            }
            for (int c = 0; c < 4; ++c) mid[(static_cast<usize>(y) * static_cast<usize>(tw) + static_cast<usize>(x)) * 4 + static_cast<usize>(c)] = acc[c];
        }
    }
    std::vector<float> out(static_cast<usize>(tw) * static_cast<usize>(th) * 4, 0.f);
    for (int y = 0; y < th; ++y) {
        const float* wt = &ty.w[static_cast<usize>(y) * static_cast<usize>(ty.stride)];
        for (int x = 0; x < tw; ++x) {
            float acc[4] = {0, 0, 0, 0};
            for (int j = 0; j < ty.count[static_cast<usize>(y)]; ++j) {
                const float* px = &mid[(static_cast<usize>(ty.first[static_cast<usize>(y)] + j) * static_cast<usize>(tw) + static_cast<usize>(x)) * 4];
                for (int c = 0; c < 4; ++c) acc[c] += wt[j] * px[c];
            }
            for (int c = 0; c < 4; ++c) out[(static_cast<usize>(y) * static_cast<usize>(tw) + static_cast<usize>(x)) * 4 + static_cast<usize>(c)] = acc[c];
        }
    }
    return out;
}

struct Box {
    std::vector<u32> idx;
    int axis = 0;
    int range = 0;
};

void medianCut(std::vector<u8>& rgba, int colors) {
    const usize n = rgba.size() / 4;
    auto measure = [&](Box& b) {
        u8 lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
        for (u32 i : b.idx) {
            for (int c = 0; c < 3; ++c) {
                lo[c] = std::min(lo[c], rgba[i * 4 + static_cast<u32>(c)]);
                hi[c] = std::max(hi[c], rgba[i * 4 + static_cast<u32>(c)]);
            }
        }
        b.range = -1;
        for (int c = 0; c < 3; ++c) {
            if (hi[c] - lo[c] > b.range) {
                b.range = hi[c] - lo[c];
                b.axis = c;
            }
        }
    };
    std::vector<Box> boxes(1);
    boxes[0].idx.resize(n);
    std::iota(boxes[0].idx.begin(), boxes[0].idx.end(), 0u);
    measure(boxes[0]);
    while (static_cast<int>(boxes.size()) < colors) {
        int pick = -1;
        double pickScore = 0.0;
        for (usize i = 0; i < boxes.size(); ++i) {
            if (boxes[i].idx.size() < 2 || boxes[i].range <= 0) continue;
            const double score = static_cast<double>(boxes[i].range) * static_cast<double>(boxes[i].idx.size());
            if (score > pickScore) {
                pickScore = score;
                pick = static_cast<int>(i);
            }
        }
        if (pick < 0) break;
        Box& b = boxes[static_cast<usize>(pick)];
        const int axis = b.axis;
        const usize mid = b.idx.size() / 2;
        std::nth_element(b.idx.begin(), b.idx.begin() + static_cast<std::ptrdiff_t>(mid), b.idx.end(),
                         [&](u32 x, u32 y) { return rgba[x * 4 + static_cast<u32>(axis)] < rgba[y * 4 + static_cast<u32>(axis)]; });
        Box upper;
        upper.idx.assign(b.idx.begin() + static_cast<std::ptrdiff_t>(mid), b.idx.end());
        b.idx.resize(mid);
        measure(b);
        measure(upper);
        boxes.push_back(std::move(upper));
    }
    for (const Box& b : boxes) {
        if (b.idx.empty()) continue;
        u64 sum[3] = {0, 0, 0};
        for (u32 i : b.idx) {
            for (int c = 0; c < 3; ++c) sum[c] += rgba[i * 4 + static_cast<u32>(c)];
        }
        for (int c = 0; c < 3; ++c) {
            const u8 v = static_cast<u8>((sum[c] + b.idx.size() / 2) / b.idx.size());
            for (u32 i : b.idx) rgba[i * 4 + static_cast<u32>(c)] = v;
        }
    }
}

} // namespace

TextureData ps1Texture(const std::vector<u8>& rgba, u32 width, u32 height, int maxSide, int colors) {
    const u32 tw = std::min(pow2Floor(width), static_cast<u32>(maxSide));
    const u32 th = pow2Floor(std::max<u32>(1, static_cast<u32>(std::lround(static_cast<double>(height) * tw / width))));
    int w = static_cast<int>(width), h = static_cast<int>(height);
    const int fx = std::max(1, w / static_cast<int>(tw) / 3), fy = std::max(1, h / static_cast<int>(th) / 3);
    std::vector<float> f;
    if (fx > 1 || fy > 1) {
        int ow = 0, oh = 0;
        f = boxReduceU8(rgba, w, h, fx, fy, ow, oh);
        w = ow;
        h = oh;
    } else {
        f.resize(static_cast<usize>(w) * static_cast<usize>(h) * 4);
        for (usize i = 0; i < static_cast<usize>(w) * static_cast<usize>(h); ++i) {
            const float a = static_cast<float>(rgba[i * 4 + 3]) / 255.f;
            f[i * 4 + 0] = static_cast<float>(rgba[i * 4 + 0]) * a;
            f[i * 4 + 1] = static_cast<float>(rgba[i * 4 + 1]) * a;
            f[i * 4 + 2] = static_cast<float>(rgba[i * 4 + 2]) * a;
            f[i * 4 + 3] = static_cast<float>(rgba[i * 4 + 3]);
        }
    }
    std::vector<float> small = (w == static_cast<int>(tw) && h == static_cast<int>(th)) ? f : resample(f, w, h, static_cast<int>(tw), static_cast<int>(th));
    std::vector<u8> px(static_cast<usize>(tw) * th * 4);
    u8 minA = 255;
    for (usize i = 0; i < static_cast<usize>(tw) * th; ++i) {
        const float a = std::clamp(small[i * 4 + 3], 0.f, 255.f);
        const float inv = a > 0.5f ? 255.f / a : 0.f;
        for (int c = 0; c < 3; ++c) px[i * 4 + static_cast<usize>(c)] = static_cast<u8>(std::clamp(std::lround(small[i * 4 + static_cast<usize>(c)] * inv), 0l, 255l));
        px[i * 4 + 3] = static_cast<u8>(std::lround(a));
        minA = std::min(minA, px[i * 4 + 3]);
    }
    if (colors > 0) medianCut(px, colors);
    if (minA < 250) {
        for (usize i = 0; i < static_cast<usize>(tw) * th; ++i) px[i * 4 + 3] = static_cast<u8>(std::lround(px[i * 4 + 3] / 255.0 * 15.0) * 17);
    }
    TextureData t;
    t.format = rhi::Format::RGBA8_SRGB;
    t.width = tw;
    t.height = th;
    t.mips.push_back(px);
    u32 mw = tw, mh = th;
    while (mw > 1 || mh > 1) {
        const std::vector<u8>& prev = t.mips.back();
        const u32 nw = std::max(1u, mw / 2), nh = std::max(1u, mh / 2);
        std::vector<u8> next(static_cast<usize>(nw) * nh * 4);
        for (u32 y = 0; y < nh; ++y) {
            for (u32 x = 0; x < nw; ++x) {
                const u32 x0 = std::min(x * 2, mw - 1), x1 = std::min(x * 2 + 1, mw - 1);
                const u32 y0 = std::min(y * 2, mh - 1), y1 = std::min(y * 2 + 1, mh - 1);
                for (u32 c = 0; c < 4; ++c) {
                    const u32 s = prev[(static_cast<usize>(y0) * mw + x0) * 4 + c] + prev[(static_cast<usize>(y0) * mw + x1) * 4 + c] +
                                  prev[(static_cast<usize>(y1) * mw + x0) * 4 + c] + prev[(static_cast<usize>(y1) * mw + x1) * 4 + c];
                    next[(static_cast<usize>(y) * nw + x) * 4 + c] = static_cast<u8>((s + 2) / 4);
                }
            }
        }
        t.mips.push_back(std::move(next));
        mw = nw;
        mh = nh;
    }
    return t;
}

} // namespace te::assets
