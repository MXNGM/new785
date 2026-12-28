#include "te/osm/station_generator.hpp"
#include "te/osm/pbf.hpp"
#include "te/core/building_tints.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <charconv>
#include <tuple>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace te::osm {
namespace {

using V = glm::dvec2; // x east, y = z south
using Cubic = std::array<V, 4>;

constexpr double kPi = 3.14159265358979323846;
constexpr double kInf = std::numeric_limits<double>::infinity();

constexpr double kConnectorLength = 50.0;
constexpr double kConnectorSpacing = 4.0;
constexpr double kConnectorStripWidth = 30.0;
constexpr double kStationSearch = 15000.0;
constexpr double kExitGroupDist = 10.0;
constexpr double kExitGroupAngle = 20.0;
constexpr double kNameAngle = 35.0;
constexpr std::array<double, 7> kTransitionLengths{40.0, 50.0, 60.0, 80.0, 100.0, 120.0, 150.0};
constexpr double kTransitionGoodRadius = 1000.0;
constexpr double kTransitionWarnRadius = 300.0;
constexpr double kTreeTrackClear = 6.0;
constexpr double kTreeRoadClear = 2.0;
constexpr double kBuildingTrackClear = 3.0;
constexpr double kBuildingRoadClear = 0.4; // walls keep this far from the road edge [m]
constexpr usize kTreesPerLine = 16;
constexpr double kPlatformJoinGap = 6.0;
constexpr double kPlatformSnapReach = 30.0;
constexpr double kPlatformEdge = 1.75;
constexpr double kPlatformParallel = 0.94;
constexpr double kZoneOpen = 10.0;
constexpr double kZoneForest = 250.0;
constexpr double kRailHead = 0.45;
constexpr double kHouseMaxArea = 400.0;
constexpr double kHouseMaxHeight = 12.0;
constexpr double kHouseRectFill = 0.75;
constexpr double kRoofPitch = 0.7;
constexpr double kFenceTrackClear = 3.0;
constexpr double kPropSpacing = 40.0;
constexpr double kLampSpacing = 25.0;
constexpr double kMaxPiece = 60.0;
constexpr std::string_view kGauge = "1435";

constexpr std::array<std::string_view, 13> kNoTreeLanduse{"farmland", "railway", "industrial", "commercial", "retail",
                                                          "construction", "garages", "quarry", "landfill", "brownfield",
                                                          "allotments", "cemetery", "military"};

double roadWidth(std::string_view hw) {
    static const std::map<std::string_view, double> k{
        {"motorway", 11.0}, {"trunk", 8.0},     {"primary", 8.0},      {"secondary", 7.0},  {"tertiary", 6.5},
        {"residential", 5.5}, {"unclassified", 5.5}, {"road", 5.5},    {"living_street", 5.0}, {"busway", 6.5},
        {"service", 3.5},   {"track", 3.0},     {"footway", 2.0},      {"path", 2.0},       {"cycleway", 2.0},
        {"pedestrian", 2.0}, {"bridleway", 2.0}};
    const auto it = k.find(hw);
    return it == k.end() ? 0.0 : it->second;
}

bool oneOf(std::string_view v, std::initializer_list<std::string_view> list) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

// ---------------------------------------------------------------- geometry

V norm(V v) {
    const double l = std::hypot(v.x, v.y);
    return l > 1e-9 ? V{v.x / l, v.y / l} : V{0.0, 0.0};
}
double dist(V a, V b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
double dot2(V a, V b) {
    return a.x * b.x + a.y * b.y;
}
V lerp(V a, V b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}
double floorDiv(double v, double c) {
    return std::floor(v / c);
}
i64 cellOf(double v, double c) {
    return static_cast<i64>(std::floor(v / c));
}
u64 cellKey(i64 ix, i64 iz) {
    return (static_cast<u64>(ix) << 32) ^ (static_cast<u64>(iz) & 0xffffffffu);
}

bool pointInRing(V p, const std::vector<V>& ring) {
    bool inside = false;
    usize j = ring.size() - 1;
    for (usize i = 0; i < ring.size(); ++i) {
        const V a = ring[i], b = ring[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
        j = i;
    }
    return inside;
}

std::optional<double> segSegT(V a, V b, V c, V d) {
    const V r = b - a, s = d - c;
    const double den = r.x * s.y - r.y * s.x;
    if (std::abs(den) < 1e-12) return std::nullopt;
    const V q = c - a;
    const double t = (q.x * s.y - q.y * s.x) / den;
    const double u = (q.x * r.y - q.y * r.x) / den;
    if (t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0) return t;
    return std::nullopt;
}

std::vector<double> ringCrossings(V a, V b, const std::vector<V>& ring) {
    std::vector<double> ts;
    for (usize i = 0; i < ring.size(); ++i) {
        const auto t = segSegT(a, b, ring[i], ring[(i + 1) % ring.size()]);
        if (t && *t > 1e-9 && *t < 1 - 1e-9) ts.push_back(*t);
    }
    std::sort(ts.begin(), ts.end());
    return ts;
}

double distPointSeg(V p, V a, V b) {
    const V ab = b - a;
    const double l2 = dot2(ab, ab);
    const double t = l2 < 1e-12 ? 0.0 : std::clamp(dot2(p - a, ab) / l2, 0.0, 1.0);
    return dist(p, a + ab * t);
}

double polylineLength(const std::vector<V>& pts) {
    double s = 0.0;
    for (usize i = 1; i < pts.size(); ++i) s += dist(pts[i - 1], pts[i]);
    return s;
}

V ringAreaCentroid(const std::vector<V>& ring) {
    double a = 0.0, cx = 0.0, cz = 0.0;
    for (usize i = 0; i < ring.size(); ++i) {
        const V p0 = ring[i], p1 = ring[(i + 1) % ring.size()];
        const double c = p0.x * p1.y - p1.x * p0.y;
        a += c;
        cx += (p0.x + p1.x) * c;
        cz += (p0.y + p1.y) * c;
    }
    if (std::abs(a) < 1e-12) {
        V s{0.0};
        for (const V& p : ring) s += p;
        return s / static_cast<double>(ring.size());
    }
    return {cx / (3 * a), cz / (3 * a)};
}

std::vector<V> bufferPolyline(const std::vector<V>& pts, double pad) {
    std::vector<V> left, right;
    for (usize i = 0; i < pts.size(); ++i) {
        const V a = pts[i == 0 ? 0 : i - 1], b = pts[std::min(i + 1, pts.size() - 1)];
        const double dx = b.x - a.x, dz = b.y - a.y;
        double n = std::hypot(dx, dz);
        if (n == 0.0) n = 1.0;
        const V off{-dz / n * pad, dx / n * pad};
        left.push_back(pts[i] + off);
        right.push_back(pts[i] - off);
    }
    left.insert(left.end(), right.rbegin(), right.rend());
    return left;
}

std::vector<V> clipRingBox(std::vector<V> ring, const std::array<double, 4>& box) {
    struct Plane {
        int axis;
        double limit;
        bool keepLess;
    };
    const std::array<Plane, 4> planes{Plane{0, box[0], false}, Plane{0, box[2], true}, Plane{1, box[1], false},
                                      Plane{1, box[3], true}};
    for (const Plane& pl : planes) {
        auto inside = [&](V p) { return pl.keepLess ? p[pl.axis] <= pl.limit : p[pl.axis] >= pl.limit; };
        std::vector<V> out;
        for (usize i = 0; i < ring.size(); ++i) {
            const V cur = ring[i];
            const V prev = ring[i == 0 ? ring.size() - 1 : i - 1];
            if (inside(cur) != inside(prev)) {
                const double t = (pl.limit - prev[pl.axis]) / (cur[pl.axis] - prev[pl.axis]);
                out.push_back(prev + (cur - prev) * t);
            }
            if (inside(cur)) out.push_back(cur);
        }
        ring = std::move(out);
        if (ring.empty()) break;
    }
    return ring;
}

double polygonArea(const std::vector<V>& ring) {
    double s = 0.0;
    for (usize i = 0; i < ring.size(); ++i) {
        const V a = ring[i], b = ring[(i + 1) % ring.size()];
        s += a.x * b.y - b.x * a.y;
    }
    return 0.5 * s;
}

// A polygon with holes as one weakly simple ring: each hole is joined to the outline by a zero-width bridge (the bridge
// vertices appear twice), so walls and the roof of a courtyard building need no hole support. Empty when a hole cannot be joined.
std::vector<V> bridgeHoles(std::vector<V> outer, std::vector<std::vector<V>> holes) {
    if (polygonArea(outer) < 0.0) std::reverse(outer.begin(), outer.end());
    for (auto& h : holes) {
        if (polygonArea(h) > 0.0) std::reverse(h.begin(), h.end());
    }
    const auto same = [](V a, V b) { return std::hypot(a.x - b.x, a.y - b.y) < 1e-6; };
    const auto crosses = [&](V p, V q, const std::vector<V>& ring) {
        for (usize i = 0; i < ring.size(); ++i) {
            const V u = ring[i], v = ring[(i + 1) % ring.size()];
            if (same(u, p) || same(u, q) || same(v, p) || same(v, q)) continue;
            if (segSegT(p, q, u, v)) return true;
        }
        return false;
    };
    for (usize hi = 0; hi < holes.size(); ++hi) {
        const std::vector<V>& hole = holes[hi];
        if (hole.size() < 3) return {};
        std::vector<std::tuple<double, usize, usize>> pairs;
        for (usize a = 0; a < outer.size(); ++a) {
            for (usize b = 0; b < hole.size(); ++b) pairs.emplace_back(std::hypot(outer[a].x - hole[b].x, outer[a].y - hole[b].y), a, b);
        }
        std::sort(pairs.begin(), pairs.end());
        bool joined = false;
        for (const auto& [d, a, b] : pairs) {
            (void)d;
            const V p = outer[a], q = hole[b];
            const V mid = (p + q) * 0.5;
            if (!pointInRing(mid, outer) || pointInRing(mid, hole) || crosses(p, q, outer) || crosses(p, q, hole)) continue;
            bool clear = true;
            for (usize o = hi + 1; o < holes.size() && clear; ++o) clear = !crosses(p, q, holes[o]);
            if (!clear) continue;
            std::vector<V> merged(outer.begin(), outer.begin() + static_cast<std::ptrdiff_t>(a) + 1);
            for (usize k = 0; k <= hole.size(); ++k) merged.push_back(hole[(b + k) % hole.size()]);
            merged.insert(merged.end(), outer.begin() + static_cast<std::ptrdiff_t>(a), outer.end());
            outer = std::move(merged);
            joined = true;
            break;
        }
        if (!joined) return {};
    }
    return outer;
}

std::pair<double, double> obbWidth(const std::vector<V>& ring, double area) {
    bool have = false;
    double bestArea = 0.0, bestWidth = 0.0;
    for (usize i = 0; i < ring.size(); ++i) {
        const V a = ring[i], b = ring[(i + 1) % ring.size()];
        const double l = dist(a, b);
        if (l < 1e-6) continue;
        const V u = (b - a) / l;
        double su0 = kInf, su1 = -kInf, sv0 = kInf, sv1 = -kInf;
        for (const V& p : ring) {
            const double su = p.x * u.x + p.y * u.y;
            const double sv = -p.x * u.y + p.y * u.x;
            su0 = std::min(su0, su);
            su1 = std::max(su1, su);
            sv0 = std::min(sv0, sv);
            sv1 = std::max(sv1, sv);
        }
        const double w = su1 - su0, h = sv1 - sv0;
        if (!have || w * h < bestArea) {
            have = true;
            bestArea = w * h;
            bestWidth = std::min(w, h);
        }
    }
    if (!have || bestArea < 1e-6) return {0.0, 0.0};
    return {bestWidth, area / bestArea};
}

V bezier(const Cubic& c, double t) {
    const double u = 1 - t;
    return c[0] * (u * u * u) + c[1] * (3 * u * u * t) + c[2] * (3 * u * t * t) + c[3] * (t * t * t);
}
V cubicD1(const Cubic& c, double t) {
    const double u = 1 - t;
    return (c[1] - c[0]) * (3 * u * u) + (c[2] - c[1]) * (6 * u * t) + (c[3] - c[2]) * (3 * t * t);
}
V cubicD2(const Cubic& c, double t) {
    return (c[2] - c[1] * 2.0 + c[0]) * (6 * (1 - t)) + (c[3] - c[2] * 2.0 + c[1]) * (6 * t);
}
double cubicMinRadius(const Cubic& c, int n = 40) {
    double r = kInf;
    for (int i = 0; i <= n; ++i) {
        const double t = static_cast<double>(i) / n;
        const V d1 = cubicD1(c, t), d2 = cubicD2(c, t);
        const double cross = std::abs(d1.x * d2.y - d1.y * d2.x);
        const double v = std::hypot(d1.x, d1.y);
        if (cross > 1e-12) r = std::min(r, v * v * v / cross);
    }
    return r;
}
std::pair<Cubic, Cubic> cubicSplit(const Cubic& c, double t) {
    const V a = lerp(c[0], c[1], t), b = lerp(c[1], c[2], t), cc = lerp(c[2], c[3], t);
    const V d = lerp(a, b, t), e = lerp(b, cc, t);
    const V f = lerp(d, e, t);
    return {Cubic{c[0], a, d, f}, Cubic{f, e, cc, c[3]}};
}
std::vector<Cubic> cubicPieces(Cubic c, int n) {
    std::vector<Cubic> out;
    for (int i = n; i > 1; --i) {
        auto [left, right] = cubicSplit(c, 1.0 / i);
        out.push_back(left);
        c = right;
    }
    out.push_back(c);
    return out;
}
double cubicLength(const Cubic& c, int n = 32) {
    double s = 0.0;
    V prev = bezier(c, 0.0);
    for (int i = 1; i <= n; ++i) {
        const V p = bezier(c, static_cast<double>(i) / n);
        s += dist(prev, p);
        prev = p;
    }
    return s;
}
std::vector<V> cubicPoints(const Cubic& c, double step = 2.0) {
    const int n = std::max(2, static_cast<int>(std::ceil(cubicLength(c, 16) / step)));
    std::vector<V> out;
    for (int i = 0; i <= n; ++i) out.push_back(bezier(c, static_cast<double>(i) / n));
    return out;
}

V closestOnPolyline(const std::vector<V>& poly, V p) {
    bool have = false;
    double best = 0.0;
    V bq = poly[0];
    for (usize i = 1; i < poly.size(); ++i) {
        const V u = poly[i - 1], v = poly[i];
        const double dx = v.x - u.x, dz = v.y - u.y;
        const double l2 = dx * dx + dz * dz;
        const double t = l2 < 1e-12 ? 0.0 : std::clamp(((p.x - u.x) * dx + (p.y - u.y) * dz) / l2, 0.0, 1.0);
        const V q{u.x + dx * t, u.y + dz * t};
        const double d = dist(p, q);
        if (!have || d < best) {
            have = true;
            best = d;
            bq = q;
        }
    }
    return bq;
}

std::vector<V> resample(const std::vector<V>& poly, int n) {
    std::vector<double> cum{0.0};
    for (usize i = 1; i < poly.size(); ++i) cum.push_back(cum.back() + dist(poly[i - 1], poly[i]));
    std::vector<V> res;
    usize k = 0;
    for (int i = 0; i <= n; ++i) {
        const double t = cum.back() * i / n;
        while (k + 2 < poly.size() && cum[k + 1] < t) ++k;
        const double f = (t - cum[k]) / std::max(cum[k + 1] - cum[k], 1e-9);
        res.push_back(poly[k] + (poly[k + 1] - poly[k]) * f);
    }
    return res;
}

// Line pieces with a padding each, bucketed on a grid. clearance(p) = min(distance - pad).
class SegIndex {
public:
    explicit SegIndex(double cell = 25.0) : m_cell(cell) {}
    void add(V a, V b, double pad = 0.0) {
        m_maxPad = std::max(m_maxPad, pad);
        const u32 id = static_cast<u32>(m_items.size());
        m_items.push_back({a, b, pad});
        m_stamp.push_back(0);
        for (i64 ix = cellOf(std::min(a.x, b.x), m_cell); ix <= cellOf(std::max(a.x, b.x), m_cell); ++ix) {
            for (i64 iz = cellOf(std::min(a.y, b.y), m_cell); iz <= cellOf(std::max(a.y, b.y), m_cell); ++iz) {
                m_cells[cellKey(ix, iz)].push_back(id);
            }
        }
    }
    void addPolyline(const std::vector<V>& pts, double pad = 0.0) {
        for (usize i = 1; i < pts.size(); ++i) add(pts[i - 1], pts[i], pad);
    }
    double clearance(V p, double reach) const {
        const double r = reach + m_maxPad;
        double best = kInf;
        ++m_round;
        for (i64 ix = cellOf(p.x - r, m_cell); ix <= cellOf(p.x + r, m_cell); ++ix) {
            for (i64 iz = cellOf(p.y - r, m_cell); iz <= cellOf(p.y + r, m_cell); ++iz) {
                const auto it = m_cells.find(cellKey(ix, iz));
                if (it == m_cells.end()) continue;
                for (const u32 id : it->second) {
                    if (m_stamp[id] == m_round) continue;
                    m_stamp[id] = m_round;
                    const Item& item = m_items[id];
                    best = std::min(best, distPointSeg(p, item.a, item.b) - item.pad);
                }
            }
        }
        return best;
    }
    template <typename F>
    bool anyNear(V lo, V hi, F&& f) const {
        ++m_round;
        for (i64 ix = cellOf(lo.x, m_cell); ix <= cellOf(hi.x, m_cell); ++ix) {
            for (i64 iz = cellOf(lo.y, m_cell); iz <= cellOf(hi.y, m_cell); ++iz) {
                const auto it = m_cells.find(cellKey(ix, iz));
                if (it == m_cells.end()) continue;
                for (const u32 id : it->second) {
                    if (m_stamp[id] == m_round) continue;
                    m_stamp[id] = m_round;
                    if (f(m_items[id].a, m_items[id].b)) return true;
                }
            }
        }
        return false;
    }

private:
    struct Item {
        V a, b;
        double pad;
    };
    double m_cell;
    double m_maxPad = 0.0;
    std::vector<Item> m_items;
    std::unordered_map<u64, std::vector<u32>> m_cells;
    mutable std::vector<u32> m_stamp;
    mutable u32 m_round = 0;
};

template <typename Keep>
std::vector<std::vector<V>> clipPolyline(const std::vector<V>& pts, Keep&& keep, double step = 1.0, double minLen = 3.0) {
    std::vector<std::vector<V>> runs;
    std::optional<std::vector<V>> cur;
    auto edge = [&](V a, V b, bool ka) {
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 30; ++i) {
            const double m = (lo + hi) / 2;
            if (keep(a + (b - a) * m) == ka) lo = m;
            else hi = m;
        }
        return a + (b - a) * ((lo + hi) / 2);
    };
    if (keep(pts[0])) cur = std::vector<V>{pts[0]};
    for (usize s = 1; s < pts.size(); ++s) {
        const V a = pts[s - 1], b = pts[s];
        const int n = std::max(1, static_cast<int>(std::ceil(dist(a, b) / step)));
        V prev = a;
        bool kprev = keep(a);
        for (int i = 1; i <= n; ++i) {
            const V q = a + (b - a) * (static_cast<double>(i) / n);
            const bool kq = keep(q);
            if (kq != kprev) {
                const V x = edge(prev, q, kprev);
                if (kprev) {
                    if (!cur) cur = std::vector<V>{};
                    cur->push_back(x);
                    runs.push_back(std::move(*cur));
                    cur.reset();
                } else {
                    cur = std::vector<V>{x};
                }
            }
            prev = q;
            kprev = kq;
        }
        if (cur) cur->push_back(b);
    }
    if (cur) runs.push_back(std::move(*cur));
    std::vector<std::vector<V>> out;
    for (const auto& r : runs) {
        std::vector<V> r2{r[0]};
        for (usize i = 1; i < r.size(); ++i) {
            if (dist(r[i], r2.back()) > 0.05) r2.push_back(r[i]);
        }
        if (r2.size() >= 2 && polylineLength(r2) >= minLen) out.push_back(std::move(r2));
    }
    return out;
}

// Deterministic generator for props and tree variants (Python uses random.Random; outputs differ there).
class Rng {
public:
    explicit Rng(u64 seed) : m_s(seed) {}
    u64 next() {
        u64 z = (m_s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double random() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    double uniform(double a, double b) { return a + (b - a) * random(); }

private:
    u64 m_s;
};

// ---------------------------------------------------------------- generator

struct PairHash {
    usize operator()(const std::pair<i64, i64>& p) const noexcept {
        return std::hash<i64>{}(p.first * 1000003 ^ p.second);
    }
};
std::pair<i64, i64> edgeKey(i64 a, i64 b) {
    return a < b ? std::pair{a, b} : std::pair{b, a};
}

struct EdgePath {
    std::vector<i64> path;
    std::string track;
};
struct SegEnd {
    int seg = -1;
    int end = 0;
};
struct Seg {
    Cubic c;
    std::string track;
};
struct Inc {
    int ei;
    int end;
    V d;
};
struct Switch {
    int num;
    Inc c, s, dv;
    i64 node;
};
struct Cross {
    int ei = 0, end = 0;
    V b{0.0}, f{0.0};
    double len = 0.0;
    const Element* tags = nullptr;
    V outer{0.0}, inner{0.0}, fc{0.0};
    Cubic curve{};
    double radius = kInf;
    int seg = -1;
    int firstSeg = -1;
    bool hasStrip = false;
    std::vector<V> strip;
    [[nodiscard]] std::string_view tag(std::string_view k) const { return tags ? tags->tag(k) : std::string_view{}; }
};
struct Exit {
    std::vector<Cross> tracks;
    V d{0.0}, base{0.0};
    std::string name;
};
struct Platform {
    V a, b;
    double w;
};
struct BuildingClass {
    std::string name;
    double height = 8.0;
    bool flat = false;
    std::vector<std::pair<std::string, std::vector<std::string>>> match;
};
struct SignalBoxOut {
    V c;
    double top; // roof ridge above the ground [m]
    std::string name;
};
struct BuildingOut {
    double h;
    std::vector<V> ring;
    double roof;
    std::string cls;
    bool signalBox = false;
};
struct Zone {
    double density;
    std::vector<V> ring;
};
struct PropOut {
    std::string model;
    V p;
    double yaw;
    double height = 0.0, diameter = 0.0;
    double elevation = 0.0; // standing on a roof [m above the ground]
};

std::string pts2(const std::vector<V>& pts) {
    std::string s;
    for (usize i = 0; i < pts.size(); ++i) {
        if (i) s += ' ';
        s += std::format("{:.2f} {:.2f}", pts[i].x, pts[i].y);
    }
    return s;
}
std::string underscores(std::string s) {
    for (char& c : s) c = c == ' ' ? '_' : c;
    return s;
}

class Generator {
public:
    Generator(const OsmData& data, const GeneratorInput& in) : m_data(data), m_in(in) {
        m_kx = 111320.0 * std::cos(in.lat0 * kPi / 180.0);
        for (const auto& [lon, lat] : in.ringLonLat) m_ring.push_back(project(lat, lon));
        for (const Element& el : data.elements) {
            if (el.type == ElementType::Node && el.hasPos) {
                m_pos[el.id] = project(el.lat, el.lon);
                m_nodeTags[el.id] = &el;
                if (el.tag("railway") == "switch") m_switchRef[el.id] = std::string(el.tag("ref"));
            } else if (el.type == ElementType::Way) {
                m_ways.push_back(&el);
                m_wayById[el.id] = &el;
            }
        }
    }

    GeneratorResult run() {
        buildTracks();
        buildIndexes();
        buildPlatforms();
        buildRoads();
        parseClasses();
        buildBuildings();
        buildTrees();
        buildFences();
        buildProps();
        buildRoofProps();
        buildObjects();
        buildLineside();
        GeneratorResult r;
        r.text = format();
        r.summary = summary();
        r.warnings = std::move(m_warnings);
        return r;
    }

private:
    V project(double lat, double lon) const { return {(lon - m_in.lon0) * m_kx, -(lat - m_in.lat0) * 110540.0}; }
    void warn(std::string msg) { m_warnings.push_back(std::move(msg)); }
    bool inside(V p) const { return pointInRing(p, m_ring); }
    bool onBoundary(V p, double eps = 0.01) const {
        if (!inside(p)) return true;
        for (usize i = 0; i < m_ring.size(); ++i) {
            if (distPointSeg(p, m_ring[i], m_ring[(i + 1) % m_ring.size()]) < eps) return true;
        }
        return false;
    }
    i64 newNode(V p) {
        const i64 id = m_nextId--;
        m_pos[id] = p;
        return id;
    }
    V pos(i64 id) const { return m_pos.at(id); }
    std::vector<V> pathPts(const std::vector<i64>& path) const {
        std::vector<V> pts;
        pts.reserve(path.size());
        for (const i64 n : path) pts.push_back(pos(n));
        return pts;
    }
    std::vector<V> wayPts(const Element& w) const {
        std::vector<V> pts;
        for (const i64 n : w.nodes) {
            const auto it = m_pos.find(n);
            if (it != m_pos.end()) pts.push_back(it->second);
        }
        return pts;
    }

    // ---- tracks

    void addEdge(i64 u, i64 v, const std::string& track) {
        auto link = [&](i64 a, i64 b) {
            auto [it, fresh] = m_adj.try_emplace(a);
            if (fresh) m_adjOrder.push_back(a);
            if (std::find(it->second.begin(), it->second.end(), b) == it->second.end()) it->second.push_back(b);
        };
        link(u, v);
        link(v, u);
        m_edgeTrack[edgeKey(u, v)] = track;
    }
    usize degree(i64 n) const {
        const auto it = m_adj.find(n);
        return it == m_adj.end() ? 0 : it->second.size();
    }

    void buildGraph() {
        std::map<std::string, int> skipped;
        for (const Element* w : m_ways) {
            if (w->tag("railway") != "rail") continue;
            std::string gauge(w->tag("gauge"));
            if (!w->hasTag("gauge")) gauge = kGauge;
            if (gauge != kGauge) {
                ++skipped[gauge];
                continue;
            }
            const std::string track(w->tag("railway:track_ref"));
            std::vector<i64> ids;
            for (const i64 n : w->nodes) {
                if (m_pos.count(n)) ids.push_back(n);
            }
            for (usize i = 1; i < ids.size(); ++i) {
                const i64 u = ids[i - 1], v = ids[i];
                if (u == v) continue;
                const V a = pos(u), b = pos(v);
                std::vector<i64> chain{u};
                for (const double t : ringCrossings(a, b, m_ring)) chain.push_back(newNode(a + (b - a) * t));
                chain.push_back(v);
                for (usize k = 1; k + 1 < chain.size(); ++k) m_boundary.insert(chain[k]);
                for (usize k = 1; k < chain.size(); ++k) {
                    const i64 p = chain[k - 1], q = chain[k];
                    const V mid = lerp(pos(p), pos(q), 0.5);
                    if (!inside(mid)) continue;
                    addEdge(p, q, track);
                    m_edgeTags[edgeKey(p, q)] = w;
                    for (const i64 nn : {p, q}) {
                        if (nn >= 0 && onBoundary(pos(nn))) m_boundary.insert(nn);
                    }
                }
            }
        }
        for (const auto& [g, n] : skipped) warn(std::format("skipped {} way(s) with gauge {}", n, g));
        walkEdges();
    }

    void walkEdges() {
        auto through = [&](i64 node, i64 cameFrom) {
            const V dIn = norm(pos(node) - pos(cameFrom));
            i64 best = 0;
            bool have = false;
            double bd = -2.0;
            for (const i64 nb : m_adj.at(node)) {
                if (nb == cameFrom) continue;
                const double d = dot2(norm(pos(nb) - pos(node)), dIn);
                if (d > bd) {
                    best = nb;
                    bd = d;
                    have = true;
                }
            }
            return have ? std::optional<i64>(best) : std::nullopt;
        };
        std::unordered_set<i64> hairpin;
        for (const i64 n : m_adjOrder) {
            const auto& nbs = m_adj.at(n);
            if (nbs.size() != 2) continue;
            const V a = norm(pos(nbs[0]) - pos(n)), b = norm(pos(nbs[1]) - pos(n));
            if (dot2(a, b) > std::cos(80.0 * kPi / 180.0)) hairpin.insert(n);
        }
        auto isTopo = [&](i64 n) {
            const usize deg = degree(n);
            return deg == 1 || deg == 3 || deg > 4 || hairpin.count(n) != 0;
        };
        std::unordered_set<std::pair<i64, i64>, PairHash> seen;
        for (const i64 start : m_adjOrder) {
            if (!isTopo(start)) continue;
            for (const i64 nb : m_adj.at(start)) {
                if (seen.count(edgeKey(start, nb))) continue;
                std::vector<i64> path{start};
                i64 prev = start, cur = nb;
                seen.insert(edgeKey(prev, cur));
                while (!isTopo(cur)) {
                    path.push_back(cur);
                    std::optional<i64> nxt;
                    if (degree(cur) == 4) {
                        nxt = through(cur, prev);
                    } else {
                        for (const i64 x : m_adj.at(cur)) {
                            if (x != prev) {
                                nxt = x;
                                break;
                            }
                        }
                    }
                    if (!nxt || seen.count(edgeKey(cur, *nxt))) break;
                    seen.insert(edgeKey(cur, *nxt));
                    prev = cur;
                    cur = *nxt;
                }
                path.push_back(cur);
                if (path.size() >= 2 && !(path.front() == path.back() && path.size() < 3)) {
                    const auto it = m_edgeTrack.find(edgeKey(path[0], path[1]));
                    m_edges.push_back({path, it == m_edgeTrack.end() ? std::string() : it->second});
                }
            }
        }
    }

    static V exitDir(const std::vector<V>& pts, double back = 30.0) {
        const V end = pts.back();
        double acc = 0.0;
        V q = pts[pts.size() - 2];
        for (usize i = pts.size() - 1; i > 0; --i) {
            acc += dist(pts[i], pts[i - 1]);
            q = pts[i - 1];
            if (acc >= back) break;
        }
        return norm(end - q);
    }

    void findExits() {
        std::vector<Cross> cross;
        for (usize ei = 0; ei < m_edges.size(); ++ei) {
            const auto& path = m_edges[ei].path;
            for (int end = 0; end < 2; ++end) {
                const i64 node = end ? path.back() : path.front();
                if (!m_boundary.count(node)) continue;
                std::vector<i64> p = path;
                if (!end) std::reverse(p.begin(), p.end());
                const auto pts = pathPts(p);
                Cross c;
                c.ei = static_cast<int>(ei);
                c.end = end;
                c.b = pts.back();
                c.f = exitDir(pts);
                c.len = polylineLength(pts);
                const auto it = m_edgeTags.find(edgeKey(path[0], path[1]));
                c.tags = it == m_edgeTags.end() ? nullptr : it->second;
                cross.push_back(std::move(c));
            }
        }
        std::vector<Cross> kept;
        for (auto& c : cross) {
            if (!c.tag("service").empty()) m_stubEnds.push_back({c.ei, c.end});
            else kept.push_back(std::move(c));
        }
        cross = std::move(kept);
        std::vector<usize> parent(cross.size());
        for (usize i = 0; i < parent.size(); ++i) parent[i] = i;
        auto root = [&](usize i) {
            while (parent[i] != i) {
                parent[i] = parent[parent[i]];
                i = parent[i];
            }
            return i;
        };
        const double cosLim = std::cos(kExitGroupAngle * kPi / 180.0);
        for (usize i = 0; i < cross.size(); ++i) {
            for (usize j = i + 1; j < cross.size(); ++j) {
                if (dist(cross[i].b, cross[j].b) <= kExitGroupDist && dot2(cross[i].f, cross[j].f) >= cosLim) {
                    parent[root(i)] = root(j);
                }
            }
        }
        std::vector<usize> groupRoots;
        std::unordered_map<usize, std::vector<Cross>> groups;
        for (usize i = 0; i < cross.size(); ++i) {
            const usize r = root(i);
            if (!groups.count(r)) groupRoots.push_back(r);
            groups[r].push_back(cross[i]);
        }
        auto sumDir = [](const std::vector<Cross>& g) {
            V s{0.0};
            for (const auto& c : g) s += c.f;
            return norm(s);
        };
        std::vector<std::vector<Cross>> chunks;
        for (const usize r : groupRoots) {
            auto& g = groups[r];
            if (g.size() > 2) {
                const V d = sumDir(g);
                std::stable_sort(g.begin(), g.end(), [&](const Cross& a, const Cross& b) {
                    return -dot2(a.b, V{d.y, -d.x}) < -dot2(b.b, V{d.y, -d.x});
                });
                warn(std::format("exit at ({:.0f}, {:.0f}) has {} tracks: {} connectors", g[0].b.x, g[0].b.y, g.size(),
                                 (g.size() + 1) / 2));
                for (usize i = 0; i < g.size(); i += 2) {
                    chunks.emplace_back(g.begin() + static_cast<std::ptrdiff_t>(i),
                                        g.begin() + static_cast<std::ptrdiff_t>(std::min(i + 2, g.size())));
                }
            } else {
                chunks.push_back(g);
            }
        }
        for (auto& g : chunks) {
            Exit ex;
            ex.d = sumDir(g);
            const V left{ex.d.y, -ex.d.x};
            V base{0.0};
            for (const auto& c : g) base += c.b;
            base /= static_cast<double>(g.size());
            std::stable_sort(g.begin(), g.end(), [&](const Cross& a, const Cross& b) {
                return -dot2(a.b - base, left) < -dot2(b.b - base, left);
            });
            const std::vector<double> offs =
                g.size() == 1 ? std::vector<double>{0.0} : std::vector<double>{kConnectorSpacing / 2, -kConnectorSpacing / 2};
            for (usize i = 0; i < g.size() && i < offs.size(); ++i) {
                g[i].outer = base + left * offs[i];
                g[i].inner = g[i].outer - ex.d * kConnectorLength;
            }
            g.resize(std::min(g.size(), offs.size()));
            ex.tracks = std::move(g);
            ex.base = base;
            m_exits.push_back(std::move(ex));
        }
        auto key = [](const Exit& e) {
            return std::tuple(std::round(std::atan2(e.d.x, -e.d.y) * 1e6) / 1e6, e.base.x, e.base.y);
        };
        std::stable_sort(m_exits.begin(), m_exits.end(), [&](const Exit& a, const Exit& b) { return key(a) < key(b); });
    }

    struct Hit {
        usize k;
        double t;
        double s;
    };
    struct Transition {
        V pc;
        Cubic curve;
        V fc;
    };

    static Transition transition(const std::vector<V>& pts, const std::vector<double>& cum, const Hit& hit, V inner, V d) {
        const V pc = pts[hit.k] + (pts[hit.k + 1] - pts[hit.k]) * hit.t;
        auto at = [&](double s) {
            s = std::clamp(s, 0.0, cum.back());
            usize i = cum.size() - 2;
            if (s < cum.back()) {
                for (usize j = 0; j + 1 < cum.size(); ++j) {
                    if (cum[j] <= s) i = j;
                }
            }
            const double u = (s - cum[i]) / std::max(cum[i + 1] - cum[i], 1e-9);
            return pts[i] + (pts[i + 1] - pts[i]) * u;
        };
        const V fc = norm(at(hit.s + 5.0) - at(hit.s - 5.0));
        const double h = dist(pc, inner) / 3.0;
        return {pc, Cubic{pc, pc + fc * h, inner - d * h, inner}, fc};
    }

    void cutTrack(Cross& c, V d) {
        std::vector<i64> path = m_edges[static_cast<usize>(c.ei)].path;
        if (!c.end) std::reverse(path.begin(), path.end());
        const auto pts = pathPts(path);
        std::vector<double> cum{0.0};
        for (usize i = 1; i < pts.size(); ++i) cum.push_back(cum.back() + dist(pts[i - 1], pts[i]));
        const V inner = c.inner;
        struct Best {
            double r;
            Hit hit;
            Transition tr;
        };
        std::optional<Best> best;
        for (const double lt : kTransitionLengths) {
            const double target = dot2(inner, d) - lt;
            std::optional<Hit> hit;
            for (usize k = pts.size() - 1; k > 0; --k) {
                const double da = dot2(pts[k - 1], d), db = dot2(pts[k], d);
                if (da <= target && target <= db && db - da > 1e-9) {
                    const double t = (target - da) / (db - da);
                    hit = Hit{k - 1, t, cum[k - 1] + (cum[k] - cum[k - 1]) * t};
                    break;
                }
            }
            if (!hit || hit->s < 3.0) continue;
            const Transition cand = transition(pts, cum, *hit, inner, d);
            const double r = cubicMinRadius(cand.curve);
            if (!best || r > best->r) best = Best{r, *hit, cand};
            if (r >= kTransitionGoodRadius) break;
        }
        if (!best) {
            const double s = std::min(3.0, cum.back() / 2);
            usize k = 0;
            for (usize i = 0; i + 1 < cum.size(); ++i) {
                if (cum[i] <= s) k = i;
            }
            const Hit hit{k, (s - cum[k]) / std::max(cum[k + 1] - cum[k], 1e-9), s};
            const Transition cand = transition(pts, cum, hit, inner, d);
            best = Best{cubicMinRadius(cand.curve), hit, cand};
            warn(std::format("exit track at ({:.0f}, {:.0f}): too little room for the transition", c.b.x, c.b.y));
        }
        if (best->r < kTransitionWarnRadius) {
            warn(std::format("exit track at ({:.0f}, {:.0f}): transition radius {:.0f} m", c.b.x, c.b.y, best->r));
        }
        std::vector<i64> keep;
        for (usize i = 0; i <= best->hit.k; ++i) {
            if (best->hit.s - cum[i] > 2.0 || i == 0) keep.push_back(path[i]);
        }
        keep.push_back(newNode(best->tr.pc));
        if (!c.end) std::reverse(keep.begin(), keep.end());
        m_edges[static_cast<usize>(c.ei)].path = std::move(keep);
        c.fc = best->tr.fc;
        c.curve = best->tr.curve;
        c.radius = best->r;
    }

    void densify(double step = 40.0) {
        for (auto& e : m_edges) {
            std::vector<i64> out{e.path[0]};
            for (usize i = 1; i < e.path.size(); ++i) {
                const V a = pos(e.path[i - 1]), b = pos(e.path[i]);
                const int n = static_cast<int>(std::ceil(dist(a, b) / step));
                for (int k = 1; k < n; ++k) out.push_back(newNode(a + (b - a) * (static_cast<double>(k) / n)));
                out.push_back(e.path[i]);
            }
            e.path = std::move(out);
        }
    }

    V leaveDir(const std::vector<i64>& path, bool reversed) const {
        const usize n = path.size();
        auto at = [&](usize i) { return pos(reversed ? path[n - 1 - i] : path[i]); };
        const V p0 = at(0);
        V acc{0.0};
        for (usize i = 1; i < n; ++i) {
            const V p = at(i);
            acc = p - p0;
            if (std::hypot(acc.x, acc.y) >= 8.0) break;
        }
        return norm(acc);
    }

    static u64 endKey(int ei, int end) { return static_cast<u64>(ei) * 2 + static_cast<u64>(end); }

    void switchesAndTangents() {
        std::vector<i64> order;
        std::unordered_map<i64, std::vector<Inc>> incident;
        for (usize ei = 0; ei < m_edges.size(); ++ei) {
            const auto& path = m_edges[ei].path;
            for (int end = 0; end < 2; ++end) {
                const i64 node = end ? path.back() : path.front();
                auto [it, fresh] = incident.try_emplace(node);
                if (fresh) order.push_back(node);
                it->second.push_back({static_cast<int>(ei), end, leaveDir(path, end == 1)});
            }
        }
        for (const i64 node : order) {
            const auto& inc = incident[node];
            for (const Inc& i : inc) m_tangent[endKey(i.ei, i.end)] = i.d;
            if (inc.size() != 3) continue;
            auto opp = [&](usize i) {
                double s = 0.0;
                for (usize j = 0; j < 3; ++j) {
                    if (j != i) s += dot2(inc[i].d, inc[j].d);
                }
                return s;
            };
            usize c = 0;
            for (usize i = 1; i < 3; ++i) {
                if (opp(i) < opp(c)) c = i;
            }
            std::vector<usize> br;
            for (usize i = 0; i < 3; ++i) {
                if (i != c) br.push_back(i);
            }
            const V dc = inc[c].d;
            if (dot2(inc[br[1]].d, dc) < dot2(inc[br[0]].d, dc)) std::swap(br[0], br[1]);
            const usize s = br[0], dv = br[1];
            const V line = norm(inc[s].d - dc);
            m_tangent[endKey(inc[c].ei, inc[c].end)] = -line;
            m_tangent[endKey(inc[s].ei, inc[s].end)] = line;
            m_tangent[endKey(inc[dv].ei, inc[dv].end)] = line;
            const auto it = m_switchRef.find(node);
            int num = 0;
            if (it != m_switchRef.end() && !it->second.empty() &&
                std::all_of(it->second.begin(), it->second.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) {
                num = std::atoi(it->second.c_str());
            }
            m_switches.push_back({num, inc[c], inc[s], inc[dv], node});
        }
    }

    void fitEdges() {
        for (usize ei = 0; ei < m_edges.size(); ++ei) {
            const auto pts = pathPts(m_edges[ei].path);
            std::vector<V> tans;
            for (usize i = 0; i < pts.size(); ++i) {
                std::optional<V> t;
                if (i == 0) {
                    const auto it = m_tangent.find(endKey(static_cast<int>(ei), 0));
                    if (it != m_tangent.end()) t = it->second;
                } else if (i == pts.size() - 1) {
                    const auto it = m_tangent.find(endKey(static_cast<int>(ei), 1));
                    if (it != m_tangent.end()) t = -it->second;
                } else {
                    t = norm(pts[i + 1] - pts[i - 1]);
                }
                if (!t || (t->x == 0.0 && t->y == 0.0)) {
                    const usize j = std::min(i + 1, pts.size() - 1);
                    const usize k = i == 0 ? 0 : i - 1;
                    t = norm(pts[j] - pts[k]);
                }
                tans.push_back(*t);
            }
            std::vector<usize> keep{0};
            double acc = 0.0;
            for (usize i = 1; i < pts.size(); ++i) {
                acc += dist(pts[i], pts[i - 1]);
                if (i == pts.size() - 1 || acc + dist(pts[i + 1], pts[i]) > kMaxPiece) {
                    keep.push_back(i);
                    acc = 0.0;
                }
            }
            std::vector<int> ids;
            for (usize k = 1; k < keep.size(); ++k) {
                const usize a = keep[k - 1], b = keep[k];
                const V p0 = pts[a], p3 = pts[b];
                double chord = 0.0;
                for (usize i = a; i < b; ++i) chord += dist(pts[i + 1], pts[i]);
                if (chord < 0.05) continue;
                const double h = chord / 3.0;
                ids.push_back(static_cast<int>(m_segs.size()));
                m_segs.push_back({Cubic{p0, p0 + tans[a] * h, p3 - tans[b] * h, p3}, m_edges[ei].track});
            }
            m_edgeSegs.push_back(std::move(ids));
        }
    }

    std::optional<SegEnd> edgeEnd(int ei, int end) const {
        const auto& ids = m_edgeSegs[static_cast<usize>(ei)];
        if (ids.empty()) return std::nullopt;
        return end == 0 ? SegEnd{ids.front(), 0} : SegEnd{ids.back(), 1};
    }

    int addSeg(const Cubic& c, const std::string& track) {
        m_segs.push_back({c, track});
        return static_cast<int>(m_segs.size()) - 1;
    }

    void buildTracks() {
        buildGraph();
        findExits();
        for (auto& ex : m_exits) {
            for (auto& c : ex.tracks) cutTrack(c, ex.d);
        }
        densify();
        switchesAndTangents();
        for (const auto& ex : m_exits) {
            for (const auto& c : ex.tracks) m_tangent[endKey(c.ei, c.end)] = -c.fc;
        }
        fitEdges();
        for (const auto& ids : m_edgeSegs) {
            for (usize i = 1; i < ids.size(); ++i) m_joints.push_back({SegEnd{ids[i - 1], 1}, SegEnd{ids[i], 0}});
        }
        for (auto& ex : m_exits) {
            for (auto& c : ex.tracks) {
                const std::string track = m_edges[static_cast<usize>(c.ei)].track;
                auto prev = edgeEnd(c.ei, c.end);
                if (!prev) {
                    warn("exit track vanished after the cut");
                    continue;
                }
                const int n = std::max(1, static_cast<int>(std::ceil(cubicLength(c.curve) / kMaxPiece)));
                c.firstSeg = static_cast<int>(m_segs.size());
                for (const Cubic& piece : cubicPieces(c.curve, n)) {
                    const int sid = addSeg(piece, track);
                    m_joints.push_back({*prev, SegEnd{sid, 0}});
                    prev = SegEnd{sid, 1};
                }
                const V a = c.inner, b = c.outer;
                const int sid = addSeg(Cubic{a, a + (b - a) * (1.0 / 3), a + (b - a) * (2.0 / 3), b}, track);
                m_connectorSegs.insert(sid);
                m_joints.push_back({*prev, SegEnd{sid, 0}});
                c.seg = sid;
                c.hasStrip = true;
                for (int s = c.firstSeg; s <= sid; ++s) {
                    const auto p = cubicPoints(m_segs[static_cast<usize>(s)].c);
                    c.strip.insert(c.strip.end(), p.begin(), p.end());
                }
            }
            ex.name = exitName(ex);
        }
    }

    std::string exitName(const Exit& ex) const {
        double bearing = std::fmod(std::atan2(ex.d.x, -ex.d.y) * 180.0 / kPi, 360.0);
        if (bearing < 0) bearing += 360.0;
        static constexpr std::array<std::string_view, 8> kCompass{"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        const std::string compass(kCompass[static_cast<usize>(static_cast<i64>(std::floor((bearing + 22.5) / 45.0)) % 8)]);
        std::set<std::string> refs;
        for (const auto& c : ex.tracks) {
            const auto r = c.tag("ref");
            if (!r.empty()) refs.insert(std::string(r));
        }
        const std::string line = refs.empty() ? std::string() : compass + ":" + *refs.begin();
        for (const std::string& key : {line, compass}) {
            for (const auto& [k, v] : m_in.exitNames) {
                if (k == key) return asciiName(v);
            }
        }
        bool have = false;
        std::pair<bool, double> bestKey{};
        std::string bestName;
        for (const Element& el : m_data.elements) {
            if (el.type != ElementType::Node) continue;
            const auto rw = el.tag("railway");
            if ((rw != "station" && rw != "halt") || el.tag("name").empty()) continue;
            const auto it = m_pos.find(el.id);
            if (it == m_pos.end()) continue;
            const V p = it->second;
            if (inside(p)) continue;
            const V v = p - ex.base;
            const double d = std::hypot(v.x, v.y);
            if (d < 1.0 || d > kStationSearch * 1.5) continue;
            if (dot2(v, ex.d) / d < std::cos(kNameAngle * kPi / 180.0)) continue;
            const std::pair<bool, double> key{rw != "station", d};
            if (!have || key < bestKey) {
                have = true;
                bestKey = key;
                bestName = std::string(el.tag("name"));
            }
        }
        if (have) return asciiName(bestName);
        return refs.empty() ? compass : compass + " linia " + *refs.begin();
    }

    // ---- indexes

    void buildIndexes() {
        for (const Seg& s : m_segs) m_trackIndex.addPolyline(cubicPoints(s.c));
        const double half = kConnectorStripWidth / 2;
        for (const auto& ex : m_exits) {
            const double pad = half - (ex.tracks.size() == 2 ? kConnectorSpacing / 2 : 0.0);
            for (const auto& c : ex.tracks) {
                if (c.hasStrip) m_stripIndex.addPolyline(c.strip, pad);
            }
        }
    }
    bool inStrip(V p) const { return m_stripIndex.clearance(p, 1.0) < 0.0; }

    // ---- platforms

    std::vector<Platform> osmPlatforms(const std::unordered_map<i64, V>& insidePos) const {
        constexpr double piece = 15.0, lineWidth = 4.0;
        std::vector<Platform> out;
        std::unordered_set<i64> done;
        auto isPlatform = [](const Element& el) {
            return el.tag("railway") == "platform" || (el.tag("public_transport") == "platform" && el.tag("train") == "yes");
        };
        auto add = [&](const std::vector<i64>& nodes) {
            if (nodes.size() < 2) return;
            std::vector<V> pts;
            for (const i64 n : nodes) {
                const auto it = insidePos.find(n);
                if (it != insidePos.end()) pts.push_back(it->second);
            }
            if (pts.size() < 2) return;
            std::vector<V> centre;
            std::vector<double> widths;
            const bool closed = nodes.front() == nodes.back() && pts.size() >= 4;
            if (closed) {
                const std::vector<V> ring(pts.begin(), pts.end() - 1);
                usize bi = 0, bj = 1;
                double bd = -1.0;
                for (usize i = 0; i < ring.size(); ++i) {
                    for (usize j = i + 1; j < ring.size(); ++j) {
                        const double d = dist(ring[i], ring[j]);
                        if (d > bd) {
                            bd = d;
                            bi = i;
                            bj = j;
                        }
                    }
                }
                const std::vector<V> sideA(ring.begin() + static_cast<std::ptrdiff_t>(bi),
                                           ring.begin() + static_cast<std::ptrdiff_t>(bj) + 1);
                std::vector<V> sideB(ring.begin() + static_cast<std::ptrdiff_t>(bj), ring.end());
                sideB.insert(sideB.end(), ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(bi) + 1);
                std::reverse(sideB.begin(), sideB.end());
                const int n = std::max(1, static_cast<int>(std::nearbyint(dist(ring[bi], ring[bj]) / piece)));
                for (const V& p : resample(sideA, n)) {
                    const V q = closestOnPolyline(sideB, p);
                    centre.push_back((p + q) * 0.5);
                    widths.push_back(dist(p, q));
                }
            } else {
                const int n = std::max(1, static_cast<int>(std::nearbyint(polylineLength(pts) / piece)));
                centre = resample(pts, n);
                widths.assign(centre.size(), lineWidth);
            }
            for (usize k = 0; k + 1 < centre.size(); ++k) {
                const double w = std::clamp((widths[k] + widths[k + 1]) / 2, 2.0, 15.0);
                if (dist(centre[k], centre[k + 1]) > 0.5) out.push_back({centre[k], centre[k + 1], w});
            }
        };
        for (const Element& el : m_data.elements) {
            if (el.type == ElementType::Way && !done.count(el.id) && isPlatform(el)) {
                done.insert(el.id);
                add(el.nodes);
            } else if (el.type == ElementType::Relation && isPlatform(el)) {
                for (const Member& m : el.members) {
                    if (m.type != ElementType::Way || m.role != "outer" || done.count(m.ref)) continue;
                    const auto w = m_wayById.find(m.ref);
                    if (w == m_wayById.end()) continue;
                    done.insert(m.ref);
                    add(w->second->nodes);
                }
            }
        }
        return out;
    }

    std::optional<Platform> alignToTrack(const Platform& pc, double maxAngle = 35.0) const {
        const V mid = (pc.a + pc.b) * 0.5;
        bool have = false;
        double bd = 0.0;
        const Seg* bs = nullptr;
        double bt = 0.0;
        for (const Seg& s : m_segs) {
            for (int i = 0; i <= 16; ++i) {
                const double t = i / 16.0;
                const double d = dist(bezier(s.c, t), mid);
                if (!have || d < bd) {
                    have = true;
                    bd = d;
                    bs = &s;
                    bt = t;
                }
            }
        }
        if (!have) return pc;
        V f = norm(bezier(bs->c, std::min(1.0, bt + 0.02)) - bezier(bs->c, std::max(0.0, bt - 0.02)));
        const V u = pc.b - pc.a;
        const double l = std::hypot(u.x, u.y);
        if (l < 1e-6 || std::abs(dot2(u, f)) / l < std::cos(maxAngle * kPi / 180.0)) return std::nullopt;
        if (dot2(u, f) < 0) f = -f;
        const double h = l / 2;
        return Platform{mid - f * h, mid + f * h, pc.w};
    }

    void buildPlatforms() {
        std::unordered_map<i64, V> insidePos;
        for (const auto& [id, p] : m_pos) {
            if (id >= 0 && inside(p)) insidePos[id] = p;
        }
        std::unordered_map<u64, std::vector<V>> samples;
        for (const Seg& s : m_segs) {
            for (int i = 0; i <= 40; ++i) {
                const V q = bezier(s.c, i / 40.0);
                samples[cellKey(static_cast<i64>(floorDiv(q.x, 50)), static_cast<i64>(floorDiv(q.y, 50)))].push_back(q);
            }
        }
        auto cellPts = [&](i64 cx, i64 cz) -> const std::vector<V>* {
            const auto it = samples.find(cellKey(cx, cz));
            return it == samples.end() ? nullptr : &it->second;
        };
        auto nearTrack = [&](V c, double w) {
            const i64 cx = static_cast<i64>(floorDiv(c.x, 50)), cz = static_cast<i64>(floorDiv(c.y, 50));
            for (i64 dx = -1; dx <= 1; ++dx) {
                for (i64 dz = -1; dz <= 1; ++dz) {
                    if (const auto* v = cellPts(cx + dx, cz + dz)) {
                        for (const V& q : *v) {
                            if (dist(c, q) < w / 2 + 15.0) return true;
                        }
                    }
                }
            }
            return false;
        };
        auto clearTrack = [&](const Platform& pc) -> std::optional<Platform> {
            constexpr double edge = 1.75;
            const V d = pc.b - pc.a;
            const double l = std::hypot(d.x, d.y);
            const V nrm{-d.y / l, d.x / l};
            double left = pc.w / 2, right = pc.w / 2;
            const i64 cx = static_cast<i64>(floorDiv((pc.a.x + pc.b.x) / 2, 50));
            const i64 cz = static_cast<i64>(floorDiv((pc.a.y + pc.b.y) / 2, 50));
            for (i64 ox = -1; ox <= 1; ++ox) {
                for (i64 oz = -1; oz <= 1; ++oz) {
                    const auto* v = cellPts(cx + ox, cz + oz);
                    if (!v) continue;
                    for (const V& q : *v) {
                        const double t = dot2(q - pc.a, d) / (l * l);
                        if (t < -0.15 || t > 1.15) continue;
                        const double lat = dot2(q - pc.a, nrm);
                        if (lat >= 0) left = std::min(left, lat - edge);
                        else right = std::min(right, -lat - edge);
                    }
                }
            }
            if (left + right < 1.5) return std::nullopt;
            const double sh = (left - right) / 2;
            return Platform{pc.a + nrm * sh, pc.b + nrm * sh, left + right};
        };
        auto clearOpt = [&](const std::optional<Platform>& pc) -> std::optional<Platform> {
            return pc ? clearTrack(*pc) : std::nullopt;
        };
        std::vector<std::vector<std::optional<Platform>>> groups;
        std::optional<V> prevEnd;
        for (const Platform& pc : osmPlatforms(insidePos)) {
            if (!prevEnd || dist(*prevEnd, pc.a) > 1e-6) groups.emplace_back();
            prevEnd = pc.b;
            if (nearTrack((pc.a + pc.b) * 0.5, pc.w)) groups.back().push_back(clearOpt(alignToTrack(pc)));
            else groups.back().push_back(std::nullopt);
        }
        std::vector<std::vector<Platform>> runs;
        auto snap = [&](std::vector<Platform>& run) {
            runs.push_back(snapPlatform(run, clearTrack));
            run.clear();
        };
        for (auto& g : groups) {
            g.push_back(std::nullopt);
            std::vector<Platform> run;
            for (const auto& c : g) {
                if (c && !run.empty() && dist(run.back().b, c->a) > kPlatformJoinGap) snap(run);
                if (c) run.push_back(*c);
                else if (!run.empty()) snap(run);
            }
        }
        auto runLength = [](const std::vector<Platform>& r) {
            double l = 0.0;
            for (const auto& p : r) l += dist(p.a, p.b);
            return l;
        };
        std::stable_sort(runs.begin(), runs.end(), [&](const auto& x, const auto& y) { return runLength(x) > runLength(y); });
        for (const auto& r : runs) {
            usize covered = 0;
            for (const auto& pc : r) {
                const V m = (pc.a + pc.b) * 0.5;
                for (const auto& q : m_platforms) {
                    if (platformDistance(q, m) < 1.0) {
                        ++covered;
                        break;
                    }
                }
            }
            if (!r.empty() && covered * 2 < r.size()) m_platforms.insert(m_platforms.end(), r.begin(), r.end());
        }
    }

    static double platformDistance(const Platform& pc, V p) {
        const double l = dist(pc.a, pc.b);
        if (l < 1e-9) return dist(p, pc.a);
        const V u = (pc.b - pc.a) / l;
        const double along = dot2(p - pc.a, u);
        const double across = std::abs(-(p.x - pc.a.x) * u.y + (p.y - pc.a.y) * u.x);
        return std::hypot(std::max({-along, along - l, 0.0}), std::max(across - pc.w / 2, 0.0));
    }

    struct Near {
        double absLat;
        V q;
        V f;
        double lat;
    };

    std::optional<Near> trackNear(V p, V u, double sign = 0.0, std::optional<double> target = std::nullopt) const {
        if (m_platCells.empty()) {
            for (const Seg& s : m_segs) {
                const auto pts = cubicPoints(s.c);
                for (usize i = 1; i < pts.size(); ++i) {
                    const V a = pts[i - 1], b = pts[i];
                    const u32 id = static_cast<u32>(m_platPieces.size());
                    m_platPieces.push_back({a, b});
                    m_platStamp.push_back(0);
                    for (i64 ix = static_cast<i64>(floorDiv(std::min(a.x, b.x), 32)); ix <= static_cast<i64>(floorDiv(std::max(a.x, b.x), 32)); ++ix) {
                        for (i64 iz = static_cast<i64>(floorDiv(std::min(a.y, b.y), 32)); iz <= static_cast<i64>(floorDiv(std::max(a.y, b.y), 32)); ++iz) {
                            m_platCells[cellKey(ix, iz)].push_back(id);
                        }
                    }
                }
            }
        }
        std::optional<Near> best;
        double bestKey = 0.0;
        ++m_platRound;
        const i64 cx = static_cast<i64>(floorDiv(p.x, 32)), cz = static_cast<i64>(floorDiv(p.y, 32));
        for (i64 dx = -1; dx <= 1; ++dx) {
            for (i64 dz = -1; dz <= 1; ++dz) {
                const auto it = m_platCells.find(cellKey(cx + dx, cz + dz));
                if (it == m_platCells.end()) continue;
                for (const u32 id : it->second) {
                    if (m_platStamp[id] == m_platRound) continue;
                    m_platStamp[id] = m_platRound;
                    const auto [a, b] = m_platPieces[id];
                    const V ab = b - a;
                    const double l2 = dot2(ab, ab);
                    if (l2 < 1e-12) continue;
                    double t = dot2(p - a, ab) / l2;
                    if (t < -0.05 || t > 1.05) continue;
                    t = std::clamp(t, 0.0, 1.0);
                    const V q = a + ab * t;
                    if (dist(p, q) > kPlatformSnapReach) continue;
                    V f = norm(ab);
                    if (std::abs(dot2(f, u)) < kPlatformParallel) continue;
                    if (dot2(f, u) < 0) f = -f;
                    const double lat = (p.x - q.x) * -f.y + (p.y - q.y) * f.x;
                    if (sign != 0.0 && lat * sign <= 0) continue;
                    const double key = target ? std::abs(std::abs(lat) - *target) : std::abs(lat);
                    if (!best || key < bestKey) {
                        best = Near{std::abs(lat), q, f, lat};
                        bestKey = key;
                    }
                }
            }
        }
        return best;
    }

    template <typename Clear>
    std::vector<Platform> snapPlatform(const std::vector<Platform>& run, Clear&& clearTrack) const {
        std::vector<V> ends{run.front().a}, dirs, endDirs, mids;
        for (usize i = 1; i < run.size(); ++i) ends.push_back((run[i - 1].b + run[i].a) * 0.5);
        ends.push_back(run.back().b);
        for (const auto& pc : run) {
            dirs.push_back(norm(pc.b - pc.a));
            mids.push_back((pc.a + pc.b) * 0.5);
        }
        endDirs.push_back(dirs.front());
        for (usize i = 1; i < dirs.size(); ++i) endDirs.push_back(norm(dirs[i - 1] + dirs[i]));
        endDirs.push_back(dirs.back());
        double votes = 0.0;
        bool any = false;
        for (usize i = 0; i < run.size(); ++i) {
            if (const auto n = trackNear(mids[i], dirs[i])) {
                votes += n->lat;
                any = true;
            }
        }
        if (!any) return run;
        const double sign = votes >= 0 ? 1.0 : -1.0;
        std::vector<double> ws;
        for (const auto& pc : run) ws.push_back(pc.w);
        std::sort(ws.begin(), ws.end());
        double width = ws[run.size() / 2];
        std::vector<double> offs;
        for (usize i = 0; i < run.size(); ++i) {
            if (const auto n = trackNear(mids[i], dirs[i], sign)) offs.push_back(n->absLat);
        }
        if (offs.empty()) return run;
        std::sort(offs.begin(), offs.end());
        const double edge = std::max(offs[offs.size() / 2] - width / 2, kPlatformEdge);
        std::vector<Near> base;
        for (usize i = 0; i < ends.size(); ++i) {
            const auto n = trackNear(ends[i], endDirs[i], sign, edge + width / 2);
            if (!n) return run;
            base.push_back(*n);
        }
        auto pieces = [&](double w) {
            const double off = edge + w / 2;
            std::vector<V> pts;
            for (const Near& n : base) pts.push_back({n.q.x - n.f.y * sign * off, n.q.y + n.f.x * sign * off});
            std::vector<Platform> out;
            for (usize i = 1; i < pts.size(); ++i) {
                if (dist(pts[i - 1], pts[i]) > 0.5) out.push_back({pts[i - 1], pts[i], w});
            }
            return out;
        };
        std::vector<double> fits;
        for (const auto& pc : pieces(width)) {
            const auto c = clearTrack(pc);
            fits.push_back(c ? c->w : 0.0);
        }
        std::sort(fits.begin(), fits.end());
        if (!fits.empty()) width = std::max(1.5, std::min(width, fits[fits.size() / 4]));
        std::vector<Platform> out;
        for (const auto& pc : pieces(width)) {
            if (const auto c = clearTrack(pc)) out.push_back(*c);
        }
        return out;
    }

    // ---- scenery

    void buildRoads() {
        for (const Element* w : m_ways) {
            std::string_view hw = w->tag("highway");
            if (hw.empty() || w->tag("area") == "yes" || oneOf(w->tag("tunnel"), {"yes", "building_passage"})) continue;
            if (hw.size() > 5 && hw.ends_with("_link")) hw.remove_suffix(5);
            const double width = roadWidth(hw);
            if (width <= 0.0) continue;
            const auto pts = wayPts(*w);
            if (pts.size() < 2) continue;
            for (auto& run : clipPolyline(pts, [&](V p) { return inside(p) && !inStrip(p); })) {
                m_roads.emplace_back(width, std::move(run));
            }
        }
        for (const auto& [width, run] : m_roads) m_roadIndex.addPolyline(run, width / 2 + (width >= 5.0 ? 1.7 : 0.0));
    }

    static std::optional<double> num(std::string_view v) {
        std::string s(v);
        for (char& c : s) c = c == ',' ? '.' : c;
        usize a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        usize b = a;
        while (b < s.size() && !std::isspace(static_cast<unsigned char>(s[b]))) ++b;
        std::string tok = s.substr(a, b - a);
        while (!tok.empty() && tok.back() == 'm') tok.pop_back();
        if (!tok.empty() && tok[0] == '+') tok.erase(0, 1);
        double out = 0.0;
        const auto r = std::from_chars(tok.data(), tok.data() + tok.size(), out);
        if (tok.empty() || r.ec != std::errc{} || r.ptr != tok.data() + tok.size()) return std::nullopt;
        return out;
    }

    void parseClasses() {
        std::string_view txt = m_in.buildingClasses;
        while (!txt.empty()) {
            const auto nl = txt.find('\n');
            std::string_view ln = txt.substr(0, nl);
            txt = nl == std::string_view::npos ? std::string_view{} : txt.substr(nl + 1);
            if (const auto h = ln.find('#'); h != std::string_view::npos) ln = ln.substr(0, h);
            std::vector<std::string_view> tok;
            for (usize i = 0; i < ln.size();) {
                while (i < ln.size() && std::isspace(static_cast<unsigned char>(ln[i]))) ++i;
                const usize b = i;
                while (i < ln.size() && !std::isspace(static_cast<unsigned char>(ln[i]))) ++i;
                if (i > b) tok.push_back(ln.substr(b, i - b));
            }
            if (tok.size() < 3) continue;
            const auto h = num(tok[1]);
            if (!h || *h <= 0) continue;
            BuildingClass c;
            c.name = std::string(tok[0]);
            c.height = *h;
            c.flat = tok[2] == "flat";
            for (usize i = 3; i < tok.size(); ++i) {
                const auto eq = tok[i].find('=');
                if (eq == std::string_view::npos) continue;
                std::vector<std::string> vals;
                std::string_view v = tok[i].substr(eq + 1);
                while (!v.empty()) {
                    const auto cm = v.find(',');
                    vals.emplace_back(v.substr(0, cm));
                    v = cm == std::string_view::npos ? std::string_view{} : v.substr(cm + 1);
                }
                c.match.emplace_back(std::string(tok[i].substr(0, eq)), std::move(vals));
            }
            m_classes.push_back(std::move(c));
        }
    }

    const BuildingClass* classify(const Element& w) const {
        for (const auto& c : m_classes) {
            for (const auto& [key, vals] : c.match) {
                const auto v = w.tag(key);
                if (!v.empty() && std::find(vals.begin(), vals.end(), v) != vals.end()) return &c;
            }
        }
        return nullptr;
    }

    // "@hex" of the nearest wall tint for building:colour (named or #rgb / #rrggbb), "" when the tag is absent or unreadable.
    static std::string tintSuffix(const Element& w) {
        std::string c(w.tag("building:colour"));
        if (c.empty()) c = std::string(w.tag("building:color"));
        for (char& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        static const std::map<std::string, std::string> kNames{
            {"white", "f0f0f0"}, {"cream", "e8dcb0"}, {"beige", "e8dcb0"}, {"yellow", "e8c860"}, {"orange", "d89050"}, {"red", "b84a3a"},
            {"brown", "8a6040"}, {"grey", "a0a0a0"}, {"gray", "a0a0a0"}, {"silver", "a0a0a0"}, {"green", "7a9a70"}, {"blue", "7090b8"},
            {"pink", "d8a0a0"}, {"tan", "e8dcb0"}, {"maroon", "8a6040"}, {"lightgrey", "a0a0a0"}, {"lightgray", "a0a0a0"}};
        std::string hex;
        if (const auto it = kNames.find(c); it != kNames.end()) {
            hex = it->second;
        } else if (!c.empty() && c[0] == '#' && (c.size() == 7 || c.size() == 4)) {
            for (usize i = 1; i < c.size(); ++i) {
                if (!std::isxdigit(static_cast<unsigned char>(c[i]))) return {};
                hex += c[i];
                if (c.size() == 4) hex += c[i];
            }
        } else {
            return {};
        }
        const auto channel = [&](usize k) { return std::stoi(hex.substr(k * 2, 2), nullptr, 16); };
        const int r = channel(0), g = channel(1), b = channel(2);
        std::string_view best = kBuildingTints[0];
        int bestD = 1 << 30;
        for (const std::string_view t : kBuildingTints) {
            const int tr = std::stoi(std::string(t.substr(0, 2)), nullptr, 16), tg = std::stoi(std::string(t.substr(2, 2)), nullptr, 16),
                      tb = std::stoi(std::string(t.substr(4, 2)), nullptr, 16);
            const int d = (r - tr) * (r - tr) + (g - tg) * (g - tg) + (b - tb) * (b - tb);
            if (d < bestD) {
                bestD = d;
                best = t;
            }
        }
        return "@" + std::string(best);
    }

    // "^kind" (a roof texture of the pack: tiles_red, tiles_brown, slate, metal_grey, metal_rust, flat_tar, flat_gravel, copper)
    // from roof:material and roof:colour, "" when neither says anything usable.
    static std::string roofSuffix(const Element& w) {
        std::string m(w.tag("roof:material"));
        std::string c(w.tag("roof:colour"));
        if (c.empty()) c = std::string(w.tag("roof:color"));
        for (char& ch : m) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (char& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        // colour class: 0 unknown, 1 red / orange, 2 brown, 3 grey / black, 4 green, 5 white / light
        int tone = 0;
        static const std::map<std::string, int> kNames{{"red", 1}, {"orange", 1}, {"brown", 2}, {"maroon", 2}, {"grey", 3}, {"gray", 3},
                                                       {"black", 3}, {"darkgrey", 3}, {"darkgray", 3}, {"silver", 5}, {"white", 5}, {"green", 4}};
        if (const auto it = kNames.find(c); it != kNames.end()) {
            tone = it->second;
        } else if (!c.empty() && c[0] == '#' && (c.size() == 7 || c.size() == 4)) {
            std::string hex;
            for (usize i = 1; i < c.size(); ++i) {
                if (!std::isxdigit(static_cast<unsigned char>(c[i]))) return {};
                hex += c[i];
                if (c.size() == 4) hex += c[i];
            }
            const int r = std::stoi(hex.substr(0, 2), nullptr, 16), g = std::stoi(hex.substr(2, 2), nullptr, 16), b = std::stoi(hex.substr(4, 2), nullptr, 16);
            const int mx = std::max({r, g, b}), mn = std::min({r, g, b});
            if (mx - mn < 28) tone = mx < 110 ? 3 : 5;
            else if (g > r && g >= b) tone = 4;
            else if (r > g + 20 && r > b + 20) tone = r > 150 ? 1 : 2;
        }
        std::string kind;
        if (oneOf(m, {"roof_tiles", "tiles", "tile", "clay_tiles"})) kind = tone == 2 ? "tiles_brown" : "tiles_red";
        else if (oneOf(m, {"slate", "stone", "stone_slate"})) kind = "slate";
        else if (oneOf(m, {"metal", "metal_sheet", "steel", "zinc", "tin", "aluminium", "eternit", "asbestos", "concrete"})) kind = tone == 2 || tone == 1 ? "metal_rust" : "metal_grey";
        else if (oneOf(m, {"tar_paper", "bitumen", "asphalt", "roofing_felt", "felt"})) kind = "flat_tar";
        else if (oneOf(m, {"gravel", "stone_gravel"})) kind = "flat_gravel";
        else if (m == "copper") kind = "copper";
        else if (m.empty()) {
            if (tone == 1) kind = "tiles_red";
            else if (tone == 2) kind = "tiles_brown";
            else if (tone == 3) kind = "slate";
            else if (tone == 4) kind = "copper";
            else if (tone == 5) kind = "metal_grey";
        }
        return kind.empty() ? std::string() : "^" + kind;
    }

    static double explicitHeight(const Element& w) {
        if (const auto h = num(w.tag("height")); h && *h > 0) return *h;
        if (const auto lv = num(w.tag("building:levels")); lv && *lv > 0) return *lv * 3.0 + 1.0;
        return 0.0;
    }

    static double buildingHeight(const Element& w) {
        if (!w.tag("height").empty()) {
            if (const auto h = num(w.tag("height")); h && *h > 0) return *h;
        }
        if (!w.tag("building:levels").empty()) {
            if (const auto lv = num(w.tag("building:levels")); lv && *lv > 0) return *lv * 3.0 + 1.0;
        }
        std::string_view kind = w.tag("building");
        if (kind.empty()) kind = "yes";
        if (oneOf(kind, {"garage", "garages", "shed", "carport", "hut", "kiosk", "cabin", "toilets"})) return 4.0;
        if (oneOf(kind, {"apartments", "dormitory", "hotel", "office", "hospital"})) return 15.0;
        return 8.0;
    }

    bool buildingOk(const std::vector<V>& ring) const {
        for (const V& p : ring) {
            if (!inside(p) || inStrip(p)) return false;
        }
        for (usize i = 0; i < ring.size(); ++i) {
            const V a = ring[i], b = ring[(i + 1) % ring.size()];
            const int steps = std::max(1, static_cast<int>(std::ceil(dist(a, b) / 1.5)));
            for (int s = 0; s < steps; ++s) {
                if (m_roadIndex.clearance(a + (b - a) * (static_cast<double>(s) / steps), kBuildingRoadClear) < kBuildingRoadClear) return false;
            }
        }
        for (usize i = 0; i < ring.size(); ++i) {
            if (!ringCrossings(ring[i], ring[(i + 1) % ring.size()], m_ring).empty()) return false;
        }
        V lo{kInf, kInf}, hi{-kInf, -kInf};
        for (const V& p : ring) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        lo -= V{5.0};
        hi += V{5.0};
        return !m_trackIndex.anyNear(lo, hi, [&](V a, V b) {
            if (pointInRing(a, ring)) return true;
            for (usize i = 0; i < ring.size(); ++i) {
                const V u = ring[i], v = ring[(i + 1) % ring.size()];
                if (distPointSeg(u, a, b) < kBuildingTrackClear || distPointSeg(a, u, v) < kBuildingTrackClear ||
                    segSegT(a, b, u, v)) {
                    return true;
                }
            }
            return false;
        });
    }

    static double houseRoof(const Element& w, double h, const std::vector<V>& ring) {
        std::string_view kind = w.tag("building");
        if (kind.empty()) kind = "yes";
        if (w.tag("roof:shape") == "flat" || h > kHouseMaxHeight) return 0.0;
        const double area = std::abs(polygonArea(ring));
        const bool houseKind = oneOf(kind, {"house", "detached", "semidetached_house", "terrace", "bungalow", "farm",
                                            "cabin", "hut", "shed", "residential", "static_caravan", "chapel"});
        if (area > kHouseMaxArea || (!houseKind && !(kind == "yes" && area < 160.0 && h <= 9.0))) return 0.0;
        const auto [width, fill] = obbWidth(ring, area);
        if (fill < kHouseRectFill) return 0.0;
        return std::round(std::min(5.0, std::max(1.5, width * 0.5 * kRoofPitch)) * 100.0) / 100.0;
    }

    // Signal boxes (railway=signal_box ways): a house on the footprint plus a label (`sb` record) with the box's reference (ŁC, DG, B).
    void buildSignalBoxes() {
        for (const Element* w : m_ways) {
            if (w->tag("railway") != "signal_box" || w->nodes.size() < 4 || w->nodes.front() != w->nodes.back()) continue;
            auto ring = wayPts(*w);
            if (!ring.empty()) ring.pop_back();
            if (ring.size() < 3) continue;
            V c{0.0, 0.0};
            for (const V& p : ring) c += p;
            c /= static_cast<double>(ring.size());
            if (!inside(c)) continue;
            double h = explicitHeight(*w);
            if (h <= 0.0) {
                const std::string levels(w->tag("building:levels"));
                h = 3.2 * std::clamp(std::atof(levels.c_str()), 1.0, 3.0) + 0.4;
            }
            const double roof = houseRoof(*w, h, ring);
            std::string name(w->tag("railway:ref"));
            if (name.empty()) name = std::string(w->tag("name"));
            if (name.empty()) continue;
            m_buildings.push_back({h, std::move(ring), roof, "house" + tintSuffix(*w), true});
            m_signalBoxes.push_back({c, h + roof, name});
        }
    }

    void buildBuildings() {
        buildSignalBoxes();
        for (const Element* w : m_ways) {
            const auto b = w->tag("building");
            if (b.empty() || b == "no" || !objectModel(*w).empty() || w->tag("railway") == "signal_box") continue;
            if (w->nodes.size() < 4 || w->nodes.front() != w->nodes.back()) continue;
            auto ring = wayPts(*w);
            if (!ring.empty()) ring.pop_back();
            if (ring.size() < 3) continue;
            if (!buildingOk(ring)) {
                ++m_buildingsSkipped;
                continue;
            }
            const BuildingClass* cls = classify(*w);
            double h = explicitHeight(*w);
            if (h <= 0.0) h = cls ? cls->height : buildingHeight(*w);
            const double roof = cls && cls->flat ? 0.0 : houseRoof(*w, h, ring);
            m_buildings.push_back({h, std::move(ring), roof, cls ? cls->name + tintSuffix(*w) + roofSuffix(*w) : std::string()});
        }
        // Buildings mapped as multipolygon relations (tags on the relation): every outer ring is a building; inner rings
        // (courtyards) are joined to the outline by zero-width bridges (bridgeHoles).
        for (const Element& el : m_data.elements) {
            const auto b = el.tag("building");
            if (el.type != ElementType::Relation || el.tag("type") != "multipolygon" || b.empty() || b == "no" || !objectModel(el).empty()) continue;
            const auto holes = assembleRings(memberWays(el, false));
            for (auto& ring : assembleRings(memberWays(el, true))) {
                if (ring.size() < 3) continue;
                std::vector<std::vector<V>> mine;
                for (const auto& h : holes) {
                    if (h.size() >= 3 && pointInRing(h[0], ring)) mine.push_back(h);
                }
                if (!mine.empty()) {
                    ring = bridgeHoles(std::move(ring), std::move(mine));
                    if (ring.size() < 3) {
                        ++m_buildingsSkipped;
                        continue;
                    }
                }
                if (!buildingOk(ring)) {
                    ++m_buildingsSkipped;
                    continue;
                }
                const BuildingClass* cls = classify(el);
                double h = explicitHeight(el);
                if (h <= 0.0) h = cls ? cls->height : buildingHeight(el);
                const double roof = cls && cls->flat ? 0.0 : houseRoof(el, h, ring);
                m_buildings.push_back({h, std::move(ring), roof, cls ? cls->name + tintSuffix(el) + roofSuffix(el) : std::string()});
            }
        }
        for (usize bi = 0; bi < m_buildings.size(); ++bi) {
            const auto& ring = m_buildings[bi].ring;
            V lo{kInf, kInf}, hi{-kInf, -kInf};
            for (const V& p : ring) {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            for (i64 ix = static_cast<i64>(floorDiv(lo.x, 25)); ix <= static_cast<i64>(floorDiv(hi.x, 25)); ++ix) {
                for (i64 iz = static_cast<i64>(floorDiv(lo.y, 25)); iz <= static_cast<i64>(floorDiv(hi.y, 25)); ++iz) {
                    m_bldCells[cellKey(ix, iz)].push_back(bi);
                }
            }
        }
    }

    // Chimneys and antennas on gable roofs, vents, air conditioners and antennas on flat roofs (pack ps2_buildings models c_roof_*).
    void buildRoofProps() {
        constexpr usize kMaxRoofProps = 1200;
        const world::Terrain& ground = finalTerrain();
        Rng rnd(static_cast<u64>(m_in.seed) * 0x2545F4914F6CDD1Dull + 0x726f6f66ull);
        usize count = 0;
        for (const BuildingOut& b : m_buildings) {
            if (count >= kMaxRoofProps) break;
            if (b.cls.empty() || b.ring.size() < 3 || b.signalBox) continue;
            const double area = std::abs(polygonArea(b.ring));
            if (area < 30.0) continue;
            V c{0.0};
            for (const V& q : b.ring) c += q;
            c /= static_cast<double>(b.ring.size());
            V dir{1.0, 0.0};
            double longest = 0.0;
            for (usize i = 0; i < b.ring.size(); ++i) {
                const V e = b.ring[(i + 1) % b.ring.size()] - b.ring[i];
                if (const double l = std::hypot(e.x, e.y); l > longest) {
                    longest = l;
                    dir = e / l;
                }
            }
            const V perp{-dir.y, dir.x};
            double aLo = 0.0, aHi = 0.0, pLo = 0.0, pHi = 0.0;
            for (const V& q : b.ring) {
                const V r = q - c;
                aLo = std::min(aLo, r.x * dir.x + r.y * dir.y);
                aHi = std::max(aHi, r.x * dir.x + r.y * dir.y);
                pLo = std::min(pLo, r.x * perp.x + r.y * perp.y);
                pHi = std::max(pHi, r.x * perp.x + r.y * perp.y);
            }
            double levelBase = 0.0;
            if (!ground.empty()) {
                for (const V& q : b.ring) levelBase += ground.at(q.x, q.y);
                levelBase /= static_cast<double>(b.ring.size());
            }
            auto put = [&](const char* model, V p, double lift) {
                if (!pointInRing(p, b.ring) || count >= kMaxRoofProps) return;
                if (!ground.empty()) lift += levelBase - ground.at(p.x, p.y);
                m_props.push_back({model, p, rnd.uniform(0.0, 360.0), 0.0, 0.0, lift});
                ++count;
            };
            const double yawAlong = std::atan2(dir.x, dir.y) * 180.0 / kPi;
            auto putFacing = [&](const char* model, V p, V facing, double lift) {
                if (!pointInRing(p, b.ring) || count >= kMaxRoofProps) return;
                if (!ground.empty()) lift += levelBase - ground.at(p.x, p.y);
                m_props.push_back({model, p, std::atan2(facing.x, facing.y) * 180.0 / kPi, 0.0, 0.0, lift});
                ++count;
            };
            (void)yawAlong;
            if (b.roof > 0.0) {
                if (area > 60.0 && pHi - pLo > 6.0 && rnd.random() < 0.35) {
                    const int n = (pHi - pLo > 9.0 && aHi - aLo > 12.0) ? 2 : 1;
                    for (int k = 0; k < n; ++k) {
                        const double side = rnd.random() < 0.5 ? -1.0 : 1.0;
                        const double slopeAt = (side < 0 ? pLo : pHi) * 0.5;
                        putFacing("c_roof_dormer", c + dir * rnd.uniform(aLo * 0.5, aHi * 0.5) + perp * slopeAt, perp * side, b.h + b.roof * 0.5);
                    }
                }
                if (rnd.random() < 0.6) put("c_roof_chimney", c + dir * ((rnd.random() < 0.5 ? aLo : aHi) * 0.55), b.h + b.roof * 0.85);
                if (area > 60.0 && rnd.random() < 0.12) put("c_roof_antenna", c + dir * (aHi * 0.2), b.h + b.roof);
            } else {
                const int n = area > 400.0 ? 3 : area > 120.0 ? 2 : 1;
                for (int k = 0; k < n; ++k) {
                    const V p = c + dir * rnd.uniform(aLo * 0.6, aHi * 0.6) + perp * rnd.uniform(pLo * 0.6, pHi * 0.6);
                    put(rnd.random() < 0.5 ? "c_roof_vent" : "c_roof_ac", p, b.h);
                }
                if (b.h > 12.0 && rnd.random() < 0.4) put("c_roof_antenna", c, b.h);
                if (area > 80.0 && rnd.random() < 0.35) putFacing("c_roof_skylight", c + perp * rnd.uniform(pLo * 0.4, pHi * 0.4), dir, b.h);
            }
        }
    }

    bool nearHouse(V p, double reach) const {
        const i64 cx = static_cast<i64>(floorDiv(p.x, 25)), cz = static_cast<i64>(floorDiv(p.y, 25));
        for (i64 ix = cx - 1; ix <= cx + 1; ++ix) {
            for (i64 iz = cz - 1; iz <= cz + 1; ++iz) {
                const auto it = m_bldCells.find(cellKey(ix, iz));
                if (it == m_bldCells.end()) continue;
                for (const usize bi : it->second) {
                    const auto& b = m_buildings[bi];
                    if (b.roof <= 0) continue;
                    for (const V& q : b.ring) {
                        if (dist(p, q) < reach) return true;
                    }
                }
            }
        }
        return false;
    }

    bool inBuilding(V p) const {
        const auto it = m_bldCells.find(cellKey(static_cast<i64>(floorDiv(p.x, 25)), static_cast<i64>(floorDiv(p.y, 25))));
        if (it == m_bldCells.end()) return false;
        for (const usize bi : it->second) {
            if (pointInRing(p, m_buildings[bi].ring)) return true;
        }
        return false;
    }

    int fenceKind(const Element& w, const std::vector<V>& pts) const {
        const auto ft = w.tag("fence_type"), mat = w.tag("material");
        if (w.tag("barrier") == "hedge" || ft == "hedge") return 4;
        if (mat == "brick" || ft == "brick") return 2;
        if (mat == "wood" || oneOf(ft, {"wood", "board", "picket", "split_rail", "palisade"})) return 3;
        if (oneOf(ft, {"concrete", "wall", "panel"}) || mat == "concrete") return 1;
        if (w.tag("barrier") == "wall") {
            double m = kInf;
            for (const V& q : pts) m = std::min(m, m_trackIndex.clearance(q, 40.0));
            return (m < 40.0 || w.tag("wall") == "noise_barrier") ? 1 : 2;
        }
        if (!ft.empty() || !mat.empty()) return 0;
        return nearHouse(pts[pts.size() / 2], 15.0) ? 3 : 0;
    }

    void buildFences() {
        for (const Element* w : m_ways) {
            const auto barrier = w->tag("barrier");
            if (barrier != "fence" && barrier != "wall" && barrier != "hedge") continue;
            const auto pts = wayPts(*w);
            if (pts.size() < 2) continue;
            const int kind = fenceKind(*w, pts);
            auto keep = [&](V q) {
                return inside(q) && !inStrip(q) && m_trackIndex.clearance(q, kFenceTrackClear) >= 0.0;
            };
            for (auto& run : clipPolyline(pts, keep)) m_fences.emplace_back(kind, std::move(run));
        }
    }

    void buildLineside() {
        double along = 0.0;
        bool havePrev = false;
        V prevEnd{0.0};
        for (usize pi = 0; pi < m_platforms.size(); ++pi) {
            const Platform& pl = m_platforms[pi];
            const double len = dist(pl.a, pl.b);
            if (len < 0.5) continue;
            if (!havePrev || dist(prevEnd, pl.a) > 1.0) {
                along = kLampSpacing / 2 * std::fmod(static_cast<double>(pi) * 0.618034, 1.0);
            }
            havePrev = true;
            prevEnd = pl.b;
            const V d = (pl.b - pl.a) / len;
            const double yaw = std::atan2(-d.y, d.x) * 180.0 / kPi;
            auto k = static_cast<long long>(std::floor(along / kLampSpacing)) + 1;
            while (static_cast<double>(k) * kLampSpacing < along + len) {
                const double s0 = static_cast<double>(k) * kLampSpacing - along;
                const V q = pl.a + d * s0;
                if (pl.w >= 2.4) {
                    if (k % 2 == 0 && pl.w >= 3.2) {
                        const V bq = q + d * (kLampSpacing / 2);
                        if (s0 + kLampSpacing / 2 < len) m_props.push_back({"bench", bq, yaw + ((k / 2) % 2 == 0 ? 180.0 : 0.0)});
                    }
                }
                ++k;
            }
            along += len;
        }
    }

    void buildProps() {
        Rng rnd(static_cast<u64>(m_in.seed) * 0x2545F4914F6CDD1Dull + 0x70726f7073ull);
        std::vector<V> last;
        static constexpr std::array<std::string_view, 3> kExtra{"trash-bag", "cardboard-box", "barrel"};
        for (const auto& b : m_buildings) {
            if (b.h < 6.0) continue;
            const auto& ring = b.ring;
            const usize n = ring.size();
            usize i = 0;
            for (usize k = 1; k < n; ++k) {
                if (dist(ring[k], ring[(k + 1) % n]) > dist(ring[i], ring[(i + 1) % n])) i = k;
            }
            const V a = ring[i], bb = ring[(i + 1) % n];
            const double l = dist(a, bb);
            if (l < 8.0 || rnd.random() > 0.35) continue;
            const V d = (bb - a) / l;
            V out{d.y, -d.x};
            if (polygonArea(ring) < 0) out = -out;
            const double t = rnd.uniform(0.25, 0.75);
            const V p = a + d * (l * t) + out * 2.2;
            bool bad = !inside(p) || inStrip(p) || inBuilding(p);
            for (const V& q : last) bad = bad || dist(p, q) < kPropSpacing;
            if (bad || m_trackIndex.clearance(p, 4.0) < 0.0 || m_roadIndex.clearance(p, 1.5) < 0.0) continue;
            const double yaw = std::atan2(d.y, d.x) * 180.0 / kPi;
            m_props.push_back({"dumpster", p, -yaw});
            last.push_back(p);
            if (rnd.random() < 0.5) {
                const V q = p + d * 1.9 + out * 0.4;
                const auto model = kExtra[static_cast<usize>(rnd.next() % 3)];
                m_props.push_back({std::string(model), q, rnd.uniform(0, 360)});
            }
        }
    }

    static std::string_view objectModel(const Element& el) {
        const auto mm = el.tag("man_made");
        if (mm == "chimney") return "c_chimney";
        if (mm == "silo") return "c_silo";
        if (mm == "storage_tank") return "c_tank";
        if (mm == "water_tower") return "c_water_tower";
        if (mm == "mast" || mm == "tower") return "c_mast";
        if (mm == "crane") return "c_crane";
        const auto pw = el.tag("power");
        if (pw == "tower") return "c_power_tower";
        if (pw == "pole") return "c_power_pole";
        if (pw == "transformer") return "c_transformer";
        if (el.tag("highway") == "street_lamp") return "c_street_lamp";
        return {};
    }

    bool propSpotOk(V p, double trackClear, const std::vector<V>& placed, double spacing) const {
        if (!inside(p) || inStrip(p) || inBuilding(p)) return false;
        if (m_trackIndex.clearance(p, trackClear) < 0.0 || m_roadIndex.clearance(p, 3.0) < 0.0) return false;
        for (const V& q : placed) {
            if (dist(p, q) < spacing) return false;
        }
        return true;
    }

    void buildObjects() {
        Rng rnd(static_cast<u64>(m_in.seed) * 0x2545F4914F6CDD1Dull + 0x6f626a73ull);
        std::vector<V> placed;
        for (const auto& pr : m_props) placed.push_back(pr.p);
        constexpr usize kMaxSmallObjects = 200;
        usize smallCount = 0;
        for (const Element& el : m_data.elements) {
            const auto model = objectModel(el);
            if (model.empty()) continue;
            V c{0.0};
            if (el.type == ElementType::Node && el.hasPos) {
                c = project(el.lat, el.lon);
            } else if (closedWay(el)) {
                const auto rings = assembleRings({el.id});
                if (rings.empty()) continue;
                for (const V& q : rings[0]) c += q;
                c /= static_cast<double>(rings[0].size());
            } else {
                continue;
            }
            const bool small = model == "c_street_lamp" || model == "c_power_pole";
            if (small && smallCount >= kMaxSmallObjects) continue;
            if (!inside(c) || inStrip(c) || m_trackIndex.clearance(c, small ? 3.0 : 5.0) < 0.0) continue;
            if (small) {
                bool close = false;
                for (const V& q : placed) close = close || dist(c, q) < 12.0;
                if (close) continue;
                ++smallCount;
            }
            PropOut out{std::string(model), c, rnd.uniform(0, 360)};
            if (const auto h = num(el.tag("height")); h && *h > 0.0) out.height = *h;
            if (const auto d = num(el.tag("diameter")); d && *d > 0.0) out.diameter = *d;
            m_props.push_back(std::move(out));
            placed.push_back(c);
        }
    }

    std::vector<std::vector<V>> assembleRings(const std::vector<i64>& wayIds) const {
        std::vector<std::vector<i64>> chains;
        for (const i64 id : wayIds) {
            const auto it = m_wayById.find(id);
            if (it != m_wayById.end()) chains.push_back(it->second->nodes);
        }
        std::vector<std::vector<V>> rings;
        usize head = 0;
        while (head < chains.size()) {
            std::vector<i64> cur = std::move(chains[head]);
            chains.erase(chains.begin() + static_cast<std::ptrdiff_t>(head));
            if (cur.empty()) continue;
            bool changed = true;
            while (cur.front() != cur.back() && changed) {
                changed = false;
                for (usize i = 0; i < chains.size(); ++i) {
                    auto& c = chains[i];
                    if (c.empty()) continue;
                    if (c.front() == cur.back()) {
                        cur.insert(cur.end(), c.begin() + 1, c.end());
                    } else if (c.back() == cur.back()) {
                        cur.insert(cur.end(), c.rbegin() + 1, c.rend());
                    } else if (c.back() == cur.front()) {
                        std::vector<i64> n(c.begin(), c.end());
                        n.insert(n.end(), cur.begin() + 1, cur.end());
                        cur = std::move(n);
                    } else if (c.front() == cur.front()) {
                        std::vector<i64> n(c.rbegin(), c.rend());
                        n.insert(n.end(), cur.begin() + 1, cur.end());
                        cur = std::move(n);
                    } else {
                        continue;
                    }
                    chains.erase(chains.begin() + static_cast<std::ptrdiff_t>(i));
                    changed = true;
                    break;
                }
            }
            if (cur.front() == cur.back()) {
                std::vector<V> pts;
                for (usize i = 0; i + 1 < cur.size(); ++i) {
                    const auto it = m_pos.find(cur[i]);
                    if (it != m_pos.end()) pts.push_back(it->second);
                }
                if (pts.size() >= 3) rings.push_back(std::move(pts));
            }
        }
        return rings;
    }

    static bool closedWay(const Element& el) {
        return el.type == ElementType::Way && el.nodes.size() >= 4 && el.nodes.front() == el.nodes.back();
    }
    static std::vector<i64> memberWays(const Element& el, bool outer) {
        std::vector<i64> out;
        for (const Member& m : el.members) {
            if (m.type != ElementType::Way) continue;
            if (outer ? (m.role == "outer" || m.role.empty()) : m.role == "inner") out.push_back(m.ref);
        }
        return out;
    }

    // Starting ground paint (1 m cells, te::world::PaintCell runs). Wide land use first, specific areas over it (later wins):
    // farmland 5, industrial / retail / commercial concrete 6, farmyard earth 7; then parking asphalt 4, sand and beaches 1,
    // playgrounds sand, construction / brownfield / quarry / bare rock stone 3, squares and markets concrete 6.
    // Inside the station ring only.
    std::string paintLines() const {
        std::map<std::pair<i64, i64>, int> cells;
        V ringLo{kInf, kInf}, ringHi{-kInf, -kInf};
        for (const V& q : m_ring) {
            ringLo = glm::min(ringLo, q);
            ringHi = glm::max(ringHi, q);
        }
        for (int pass = 0; pass < 2; ++pass)
        for (const Element& el : m_data.elements) {
            int material = 0;
            int prio = 1;
            const auto lu = el.tag("landuse");
            if (el.tag("amenity") == "parking") material = 4;
            else if (oneOf(el.tag("natural"), {"sand", "beach"})) material = 1;
            else if (el.tag("leisure") == "playground") material = 1;
            else if (oneOf(lu, {"construction", "brownfield", "quarry"}) || oneOf(el.tag("natural"), {"bare_rock", "scree"})) material = 3;
            else if (el.tag("amenity") == "marketplace" || el.tag("place") == "square") material = 6;
            else if (lu == "farmland") {
                material = 5;
                prio = 0;
            } else if (oneOf(lu, {"industrial", "retail", "commercial"})) {
                material = 6;
                prio = 0;
            } else if (lu == "farmyard") {
                material = 7;
                prio = 0;
            }
            if (material == 0 || prio != pass) continue;
            std::vector<std::vector<V>> rings;
            if (closedWay(el)) rings = assembleRings({el.id});
            else if (el.type == ElementType::Relation && el.tag("type") == "multipolygon") rings = assembleRings(memberWays(el, true));
            for (const auto& ring : rings) {
                if (ring.size() < 3) continue;
                V lo{kInf, kInf}, hi{-kInf, -kInf};
                for (const V& q : ring) {
                    lo = glm::min(lo, q);
                    hi = glm::max(hi, q);
                }
                lo = glm::max(lo, ringLo);
                hi = glm::min(hi, ringHi);
                if (lo.x > hi.x || lo.y > hi.y) continue;
                for (auto z = static_cast<i64>(std::floor(lo.y)); z <= static_cast<i64>(std::floor(hi.y)); ++z) {
                    for (auto x = static_cast<i64>(std::floor(lo.x)); x <= static_cast<i64>(std::floor(hi.x)); ++x) {
                        const V c{static_cast<double>(x) + 0.5, static_cast<double>(z) + 0.5};
                        if (std::abs(x) > 32767 || std::abs(z) > 32767 || !pointInRing(c, ring) || !inside(c)) continue;
                        cells[{z, x}] = material;
                    }
                }
            }
        }
        std::string out;
        for (auto it = cells.begin(); it != cells.end();) {
            const auto [z, x] = it->first;
            const int m = it->second;
            i64 n = 1;
            auto next = std::next(it);
            while (next != cells.end() && next->first.first == z && next->first.second == x + n && next->second == m) {
                ++n;
                ++next;
            }
            out += std::format("gp {} {} {} {}\n", m, z, x, n);
            it = next;
        }
        return out;
    }

    void buildTrees() {
        std::vector<Zone> zones{{kZoneOpen, m_ring}};
        std::vector<std::vector<V>> holes;
        // open land first (all of it), then forests, then forest holes, as in station_gen.py
        for (const Element& el : m_data.elements) {
            const auto lu = el.tag("landuse");
            const bool blocked = std::find(kNoTreeLanduse.begin(), kNoTreeLanduse.end(), lu) != kNoTreeLanduse.end() ||
                                 oneOf(el.tag("natural"), {"water", "wetland", "beach"}) ||
                                 oneOf(el.tag("leisure"), {"pitch", "track", "stadium", "swimming_pool"}) ||
                                 el.tag("amenity") == "parking";
            if (!blocked) continue;
            if (closedWay(el)) {
                for (auto& r : assembleRings({el.id})) zones.push_back({0.0, std::move(r)});
            } else if (el.type == ElementType::Relation && el.tag("type") == "multipolygon") {
                for (auto& r : assembleRings(memberWays(el, true))) zones.push_back({0.0, std::move(r)});
            }
        }
        for (const Element& el : m_data.elements) {
            if (!(el.tag("landuse") == "forest" || el.tag("natural") == "wood")) continue;
            if (closedWay(el)) {
                for (auto& r : assembleRings({el.id})) zones.push_back({kZoneForest, std::move(r)});
            } else if (el.type == ElementType::Relation && el.tag("type") == "multipolygon") {
                auto inner = assembleRings(memberWays(el, false));
                for (auto& r : assembleRings(memberWays(el, true))) zones.push_back({kZoneForest, std::move(r)});
                holes.insert(holes.end(), inner.begin(), inner.end());
            }
        }
        for (auto& h : holes) zones.push_back({0.0, std::move(h)});
        const double half = kConnectorStripWidth / 2;
        for (const auto& ex : m_exits) {
            const double pad = half - (ex.tracks.size() == 2 ? kConnectorSpacing / 2 : 0.0);
            for (const auto& c : ex.tracks) {
                if (c.hasStrip) zones.push_back({0.0, bufferPolyline(c.strip, pad)});
            }
        }
        V lo{kInf, kInf}, hi{-kInf, -kInf};
        for (const V& p : m_ring) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const std::array<double, 4> cut{lo.x - 20.0, lo.y - 20.0, hi.x + 20.0, hi.y + 20.0};
        for (auto& z : zones) {
            if (z.ring.size() < 3) continue;
            V rlo{kInf, kInf}, rhi{-kInf, -kInf};
            for (const V& p : z.ring) {
                rlo = glm::min(rlo, p);
                rhi = glm::max(rhi, p);
            }
            if (!(rlo.x < hi.x && rhi.x > lo.x && rlo.y < hi.y && rhi.y > lo.y)) continue;
            auto r = clipRingBox(std::move(z.ring), cut);
            if (r.size() >= 3 && std::abs(polygonArea(r)) >= 25.0) m_zones.push_back({z.density, std::move(r)});
        }
        for (const Element& el : m_data.elements) {
            if (el.type != ElementType::Node || el.tag("natural") != "tree") continue;
            const auto it = m_pos.find(el.id);
            if (it == m_pos.end()) continue;
            const V p = it->second;
            if (!inside(p) || inStrip(p) || m_trackIndex.clearance(p, kTreeTrackClear) < kTreeTrackClear ||
                m_roadIndex.clearance(p, kTreeRoadClear) < kTreeRoadClear || inBuilding(p)) {
                continue;
            }
            Rng r(static_cast<u64>(el.id) * 0x9E3779B97F4A7C15ull ^ m_in.seed);
            m_trees.emplace_back(static_cast<int>(r.next() % 3), p);
        }
    }

    // ---- output

    // Vertical profile of the tracks from the terrain: ground height at the control points of every segment (relative to the origin).
    // Segment ends that meet share a height; heights are smoothed over the network and a grade over kMaxGrade is relaxed away.
    std::vector<std::array<double, 4>> trackProfile() const {
        constexpr double kMaxGrade = 0.03, kRing = 3.0;
        std::vector<std::array<double, 4>> out(m_segs.size(), std::array<double, 4>{0.0, 0.0, 0.0, 0.0});
        const world::Terrain& t = m_in.terrain;
        if (t.empty() || m_segs.empty()) return out;
        std::map<std::pair<i64, i64>, int> ids;
        std::vector<V> pos;
        std::vector<std::array<int, 2>> ends(m_segs.size());
        std::vector<double> len(m_segs.size(), 0.0);
        const auto idOf = [&](const V& p) {
            const std::pair<i64, i64> key{std::llround(p.x * 20.0), std::llround(p.y * 20.0)};
            const auto [it, fresh] = ids.try_emplace(key, static_cast<int>(pos.size()));
            if (fresh) pos.push_back(p);
            return it->second;
        };
        for (usize i = 0; i < m_segs.size(); ++i) {
            ends[i] = {idOf(m_segs[i].c[0]), idOf(m_segs[i].c[3])};
            V prev = m_segs[i].c[0];
            for (int k = 1; k <= 24; ++k) {
                const V q = bezier(m_segs[i].c, k / 24.0);
                len[i] += dist(prev, q);
                prev = q;
            }
        }
        std::vector<double> g(pos.size());
        for (usize n = 0; n < pos.size(); ++n) {
            double sum = t.at(pos[n].x, pos[n].y);
            for (int k = 0; k < 8; ++k) {
                const double a = k * 0.78539816339744831;
                sum += t.at(pos[n].x + std::cos(a) * kRing, pos[n].y + std::sin(a) * kRing);
            }
            g[n] = sum / 9.0;
        }
        std::vector<std::vector<int>> adj(pos.size());
        for (usize i = 0; i < m_segs.size(); ++i) {
            adj[static_cast<usize>(ends[i][0])].push_back(ends[i][1]);
            adj[static_cast<usize>(ends[i][1])].push_back(ends[i][0]);
        }
        for (int pass = 0; pass < 2; ++pass) {
            std::vector<double> next = g;
            for (usize n = 0; n < pos.size(); ++n) {
                if (adj[n].empty()) continue;
                double mean = 0.0;
                for (const int o : adj[n]) mean += g[static_cast<usize>(o)];
                next[n] = 0.5 * g[n] + 0.5 * mean / static_cast<double>(adj[n].size());
            }
            g = std::move(next);
        }
        for (int pass = 0; pass < 60; ++pass) {
            bool moved = false;
            for (usize i = 0; i < m_segs.size(); ++i) {
                double& a = g[static_cast<usize>(ends[i][0])];
                double& b = g[static_cast<usize>(ends[i][1])];
                const double limit = kMaxGrade * len[i], diff = b - a;
                if (std::abs(diff) <= limit + 1e-6) continue;
                const double shift = (std::abs(diff) - limit) * 0.5;
                a += diff > 0 ? shift : -shift;
                b -= diff > 0 ? shift : -shift;
                moved = true;
            }
            if (!moved) break;
        }
        std::vector<double> grade(m_segs.size(), 0.0);
        std::vector<std::array<double, 2>> outward(m_segs.size(), std::array<double, 2>{0.0, 0.0}); // slope when leaving each end
        for (usize i = 0; i < m_segs.size(); ++i) {
            grade[i] = len[i] > 1e-6 ? (g[static_cast<usize>(ends[i][1])] - g[static_cast<usize>(ends[i][0])]) / len[i] : 0.0;
            outward[i] = {grade[i], -grade[i]};
        }
        struct Leg {
            usize seg;
            int end;
            V dir;
        };
        std::vector<std::vector<Leg>> legs(pos.size());
        for (usize i = 0; i < m_segs.size(); ++i) {
            for (int e = 0; e < 2; ++e) {
                const V d = e == 0 ? m_segs[i].c[1] - m_segs[i].c[0] : m_segs[i].c[2] - m_segs[i].c[3];
                const double l = glm::length(d);
                legs[static_cast<usize>(ends[i][static_cast<usize>(e)])].push_back({i, e, l > 1e-9 ? d / l : V{1.0, 0.0}});
            }
        }
        for (const auto& node : legs) {
            if (node.size() == 2) {
                const double m = 0.5 * (outward[node[0].seg][static_cast<usize>(node[0].end)] - outward[node[1].seg][static_cast<usize>(node[1].end)]);
                outward[node[0].seg][static_cast<usize>(node[0].end)] = m;
                outward[node[1].seg][static_cast<usize>(node[1].end)] = -m;
            } else if (node.size() == 3) {
                usize a = 0, b = 1;
                double best = 2.0;
                for (usize x = 0; x < 3; ++x) {
                    for (usize y = x + 1; y < 3; ++y) {
                        const double dp = glm::dot(node[x].dir, node[y].dir);
                        if (dp < best) {
                            best = dp;
                            a = x;
                            b = y;
                        }
                    }
                }
                const usize c = 3 - a - b;
                const double m = 0.5 * (outward[node[a].seg][static_cast<usize>(node[a].end)] - outward[node[b].seg][static_cast<usize>(node[b].end)]);
                outward[node[a].seg][static_cast<usize>(node[a].end)] = m;
                outward[node[b].seg][static_cast<usize>(node[b].end)] = -m;
                const usize same = glm::dot(node[c].dir, node[a].dir) > glm::dot(node[c].dir, node[b].dir) ? a : b;
                outward[node[c].seg][static_cast<usize>(node[c].end)] = outward[node[same].seg][static_cast<usize>(node[same].end)];
            }
        }
        for (usize i = 0; i < m_segs.size(); ++i) {
            const double a = g[static_cast<usize>(ends[i][0])], b = g[static_cast<usize>(ends[i][1])];
            const double h0 = glm::length(m_segs[i].c[1] - m_segs[i].c[0]), h1 = glm::length(m_segs[i].c[3] - m_segs[i].c[2]);
            out[i] = {a, a + outward[i][0] * h0, b + outward[i][1] * h1, b};
        }
        return out;
    }

    // The ground around the tracks follows their profile (the tracks sit on the ground; embankments and cuttings come from the terrain
    // between): the full terrain from kTerrainFree m, the track height within kTerrainFlat m.
    const world::Terrain& finalTerrain() const {
        if (!m_terrainReady) {
            m_profileFinal = trackProfile();
            m_terrainFinal = levelledTerrain(m_profileFinal);
            m_terrainReady = true;
        }
        return m_terrainFinal;
    }

    world::Terrain levelledTerrain(const std::vector<std::array<double, 4>>& profile) const {
        constexpr double kTerrainFlat = 8.0, kTerrainFree = 90.0, kBucket = 100.0, kMaxSlope = 0.5;
        world::Terrain t = m_in.terrain;
        if (t.empty() || m_segs.empty()) return t;
        struct Sample {
            V p;
            double g;
        };
        std::map<std::pair<int, int>, std::vector<Sample>> buckets;
        for (usize i = 0; i < m_segs.size(); ++i) {
            for (int k = 0; k <= 24; ++k) {
                const double u = k / 24.0;
                const V p = bezier(m_segs[i].c, u);
                buckets[{static_cast<int>(std::floor(p.x / kBucket)), static_cast<int>(std::floor(p.y / kBucket))}].push_back(
                    {p, profile[i][0] + (profile[i][3] - profile[i][0]) * u});
            }
        }
        std::vector<float> distance(t.h.size(), static_cast<float>(kTerrainFree));
        for (int k = 0; k < t.nz; ++k) {
            for (int i = 0; i < t.nx; ++i) {
                const double x = t.x0 + i * t.cell, z = t.z0 + k * t.cell;
                const int bx = static_cast<int>(std::floor(x / kBucket)), bz = static_cast<int>(std::floor(z / kBucket));
                double best = kTerrainFree, level = 0.0;
                for (int dx = -1; dx <= 1; ++dx) {
                    for (int dz = -1; dz <= 1; ++dz) {
                        const auto it = buckets.find({bx + dx, bz + dz});
                        if (it == buckets.end()) continue;
                        for (const Sample& s : it->second) {
                            const double dd = std::hypot(s.p.x - x, s.p.y - z);
                            if (dd < best) {
                                best = dd;
                                level = s.g;
                            }
                        }
                    }
                }
                float& h = t.h[static_cast<usize>(k) * static_cast<usize>(t.nx) + static_cast<usize>(i)];
                const double u = std::clamp((best - kTerrainFlat) / (kTerrainFree - kTerrainFlat), 0.0, 1.0);
                const double w = u * u * (3.0 - 2.0 * u);
                distance[static_cast<usize>(k) * static_cast<usize>(t.nx) + static_cast<usize>(i)] = static_cast<float>(best);
                if (best < kTerrainFree) {
                    const double blended = level + (static_cast<double>(h) - level) * w;
                    const double reach = kMaxSlope * std::max(0.0, best - kTerrainFlat);
                    h = static_cast<float>(level + std::clamp(blended - level, -reach, reach));
                }
            }
        }
        for (int pass = 0; pass < 3; ++pass) {
            std::vector<float> next = t.h;
            for (int k = 1; k + 1 < t.nz; ++k) {
                for (int i = 1; i + 1 < t.nx; ++i) {
                    const usize at = static_cast<usize>(k) * static_cast<usize>(t.nx) + static_cast<usize>(i);
                    if (distance[at] <= kTerrainFlat + 2.0 * t.cell || distance[at] >= kTerrainFree) continue;
                    double sum = 0.0;
                    for (int dk = -1; dk <= 1; ++dk) {
                        for (int di = -1; di <= 1; ++di) sum += t.h[at + static_cast<usize>(dk * t.nx + di)];
                    }
                    next[at] = static_cast<float>(sum / 9.0);
                }
            }
            t.h = std::move(next);
        }
        return t;
    }

    std::string format() {
        std::string out;
        auto line = [&](const std::string& s) {
            out += s;
            out += '\n';
        };
        line(std::format("# {}: generated by 785editor (te::osm::generateStation)", m_in.name));
        line("# Data (c) OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)");
        std::string station = underscores(asciiName(m_in.name));
        if (station.empty()) station = "station";
        line("station " + station);
        line(std::format("origin {:.7f} {:.7f}", m_in.lat0, m_in.lon0));
        finalTerrain();
        const std::vector<std::array<double, 4>>& profile = m_profileFinal;
        for (usize si = 0; si < m_segs.size(); ++si) {
            std::string l = "s";
            for (usize k = 0; k < 4; ++k) l += std::format(" {:.3f} {:.2f} {:.3f}", m_segs[si].c[k].x, kRailHead + profile[si][k], m_segs[si].c[k].y);
            line(l);
        }
        for (usize i = 0; i < m_segs.size(); ++i) {
            if (!m_segs[i].track.empty()) line(std::format("t {} {}", i, underscores(m_segs[i].track)));
        }
        for (const auto& [a, b] : m_joints) line(std::format("j {} {} {} {}", a.seg, a.end, b.seg, b.end));
        for (const Switch& w : m_switches) {
            const auto c = edgeEnd(w.c.ei, w.c.end), s = edgeEnd(w.s.ei, w.s.end), d = edgeEnd(w.dv.ei, w.dv.end);
            if (c && s && d) line(std::format("w {} {} {} {} {} {} {}", w.num, c->seg, c->end, s->seg, s->end, d->seg, d->end));
        }
        for (usize ei = 0; ei < m_edges.size(); ++ei) {
            const auto& path = m_edges[ei].path;
            for (int end = 0; end < 2; ++end) {
                const i64 node = end ? path.back() : path.front();
                const auto it = m_nodeTags.find(node);
                if (it == m_nodeTags.end() || it->second->tag("railway") != "buffer_stop" || degree(node) != 1) continue;
                if (const auto e = edgeEnd(static_cast<int>(ei), end)) {
                    line(std::format("b {} {}", e->seg, e->end));
                    ++m_buffers;
                }
            }
        }
        for (const auto& [ei, end] : m_stubEnds) {
            if (const auto e = edgeEnd(ei, end)) {
                line(std::format("b {} {}", e->seg, e->end));
                ++m_buffers;
            }
        }
        for (const auto& ex : m_exits) {
            std::string ends;
            int n = 0;
            for (const auto& c : ex.tracks) {
                if (c.seg < 0) continue;
                ends += std::format(" {} 1", c.seg);
                ++n;
            }
            if (n) line(std::format("c {} {}{}", n, underscores(ex.name), ends));
        }
        std::vector<usize> cand;
        for (usize i = 0; i < m_segs.size(); ++i) {
            if (m_segs[i].track == m_in.startTrack && !m_connectorSegs.count(static_cast<int>(i))) cand.push_back(i);
        }
        if (cand.empty()) {
            for (usize i = 0; i < m_segs.size(); ++i) {
                if (!m_connectorSegs.count(static_cast<int>(i))) cand.push_back(i);
            }
        }
        if (!cand.empty()) {
            usize best = cand[0];
            for (const usize i : cand) {
                if (dist(m_segs[i].c[0], m_segs[i].c[3]) > dist(m_segs[best].c[0], m_segs[best].c[3])) best = i;
            }
            line(std::format("start {} {:.2f} 1", best, dist(m_segs[best].c[0], m_segs[best].c[3]) * 0.5));
        }
        for (const Platform& p : m_platforms) {
            line(std::format("p {:.2f} {:.2f} {:.2f} {:.2f} {:.2f}", p.a.x, p.a.y, p.b.x, p.b.y, p.w));
        }
        line("ground " + pts2(m_ring));
        out += paintLines();
        for (const auto& [w, run] : m_roads) line(std::format("road {:g} ", w) + pts2(run));
        for (const auto& b : m_buildings) {
            const std::string suffix = b.cls.empty() ? std::string() : "." + b.cls;
            line((b.roof > 0 ? std::format("house{} {:g} {:g} ", suffix, b.h, b.roof) : std::format("bld{} {:g} ", suffix, b.h)) + pts2(b.ring));
        }
        for (int v = 0; v < 3; ++v) {
            std::vector<V> pts;
            for (const auto& [var, p] : m_trees) {
                if (var == v) pts.push_back(p);
            }
            for (usize i = 0; i < pts.size(); i += kTreesPerLine) {
                const std::vector<V> chunk(pts.begin() + static_cast<std::ptrdiff_t>(i),
                                           pts.begin() + static_cast<std::ptrdiff_t>(std::min(i + kTreesPerLine, pts.size())));
                line(std::format("tree {} ", v) + pts2(chunk));
            }
        }
        for (const auto& z : m_zones) line(std::format("veg {:.1f} ", z.density) + pts2(z.ring));
        for (const auto& [kind, run] : m_fences) line(std::format("fence {} ", kind) + pts2(run));
        for (const auto& p : m_props) {
            std::string l = std::format("prop {} {:.2f} {:.2f} {:.1f}", p.model, p.p.x, p.p.y, p.yaw);
            if (p.height > 0.0 || p.diameter > 0.0 || p.elevation > 0.0) l += std::format(" {:.1f} {:.1f}", p.height, p.diameter);
            if (p.elevation > 0.0) l += std::format(" {:.1f}", p.elevation);
            line(l);
        }
        for (const SignalBoxOut& b : m_signalBoxes) line(std::format("sb {:.2f} {:.2f} {:.1f} {}", b.c.x, b.c.y, b.top, underscores(b.name)));
        if (const world::Terrain& t = m_terrainFinal; !t.empty()) {
            line(std::format("hm {:.1f} {:.1f} {:.2f} {} {}", t.x0, t.z0, t.cell, t.nx, t.nz));
            for (int k = 0; k < t.nz; ++k) {
                std::string row = std::format("hr {}", k);
                for (int i = 0; i < t.nx; ++i) row += std::format(" {}", static_cast<int>(std::lround(t.node(i, k) * 100.0)));
                line(row);
            }
        }
        return out;
    }

    std::string summary() const {
        int numbered = 0, roofs = 0;
        for (const auto& w : m_switches) numbered += w.num != 0;
        for (const auto& b : m_buildings) roofs += b.roof > 0;
        std::string s = std::format("{}: {} segments, {} switches ({} numbered), {} buffer stops, {} platform pieces\n", m_in.name,
                                    m_segs.size(), m_switches.size(), numbered, m_buffers, m_platforms.size());
        for (const auto& ex : m_exits) {
            double r = kInf;
            for (const auto& c : ex.tracks) r = std::min(r, c.radius);
            const std::string rs = r > 1e5 ? std::string("straight") : std::format("radius >= {:.0f} m", r);
            s += std::format("  connector {}: {} track(s) at ({:.0f}, {:.0f}), transition {}\n", ex.name, ex.tracks.size(),
                             ex.base.x, ex.base.y, rs);
        }
        s += std::format("{} buildings ({} with gable roofs, {} skipped), {} roads, {} trees, {} vegetation zones, {} fences, "
                         "{} props",
                         m_buildings.size(), roofs, m_buildingsSkipped, m_roads.size(), m_trees.size(), m_zones.size(),
                         m_fences.size(), m_props.size());
        return s;
    }

    const OsmData& m_data;
    const GeneratorInput& m_in;
    double m_kx = 1.0;
    std::vector<V> m_ring;
    std::unordered_map<i64, V> m_pos;
    std::unordered_map<i64, const Element*> m_nodeTags;
    std::unordered_map<i64, std::string> m_switchRef;
    std::vector<const Element*> m_ways;
    std::unordered_map<i64, const Element*> m_wayById;
    i64 m_nextId = -1;
    std::vector<std::string> m_warnings;

    std::unordered_map<i64, std::vector<i64>> m_adj;
    std::vector<i64> m_adjOrder;
    std::unordered_map<std::pair<i64, i64>, std::string, PairHash> m_edgeTrack;
    std::unordered_map<std::pair<i64, i64>, const Element*, PairHash> m_edgeTags;
    std::unordered_set<i64> m_boundary;
    std::vector<EdgePath> m_edges;
    std::vector<std::pair<int, int>> m_stubEnds;
    std::vector<Exit> m_exits;
    std::unordered_map<u64, V> m_tangent;
    std::vector<Switch> m_switches;
    std::vector<Seg> m_segs;
    std::vector<std::vector<int>> m_edgeSegs;
    std::vector<std::pair<SegEnd, SegEnd>> m_joints;
    std::set<int> m_connectorSegs;
    int m_buffers = 0;

    SegIndex m_trackIndex, m_stripIndex, m_roadIndex;
    mutable std::unordered_map<u64, std::vector<u32>> m_platCells;
    mutable std::vector<std::pair<V, V>> m_platPieces;
    mutable std::vector<u32> m_platStamp;
    mutable u32 m_platRound = 0;
    std::vector<Platform> m_platforms;
    std::vector<std::pair<double, std::vector<V>>> m_roads;
    std::vector<BuildingClass> m_classes;
    std::vector<BuildingOut> m_buildings;
    std::vector<SignalBoxOut> m_signalBoxes;
    mutable bool m_terrainReady = false;
    mutable world::Terrain m_terrainFinal;
    mutable std::vector<std::array<double, 4>> m_profileFinal;
    int m_buildingsSkipped = 0;
    std::unordered_map<u64, std::vector<usize>> m_bldCells;
    std::vector<std::pair<int, std::vector<V>>> m_fences;
    std::vector<PropOut> m_props;
    std::vector<Zone> m_zones;
    std::vector<std::pair<int, V>> m_trees;
};

constexpr std::string_view kLatinBase =
    "AAAAAA?CEEEEIIII?NOOOOO??UUUUY??aaaaaa?ceeeeiiii?nooooo??uuuuy?yAaAaAaCcCcCcCcDd??EeEeEeEeEeGgGgGgGgHh??IiIiIiIiI?##"
    "JjKk?LlLlLlLlLlNnNnNnn??OoOoOo??RrRrRrSsSsSsSsTtTt??UuUuUuUuUuUuWwYyYZzZzZzs";

} // namespace

std::string asciiName(std::string_view s) {
    std::string out;
    for (usize i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        u32 cp = 0;
        usize len = 1;
        if (c < 0x80) cp = c;
        else if ((c >> 5) == 6) {
            cp = c & 0x1Fu;
            len = 2;
        } else if ((c >> 4) == 14) {
            cp = c & 0x0Fu;
            len = 3;
        } else if ((c >> 3) == 30) {
            cp = c & 0x07u;
            len = 4;
        }
        for (usize k = 1; k < len && i + k < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
        i += len;
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp == 0x132) {
            out += "IJ";
        } else if (cp == 0x133) {
            out += "ij";
        } else if (cp >= 0xC0 && cp < 0x180) {
            const char b = kLatinBase[cp - 0xC0];
            if (b != '?') out += b;
        }
    }
    const auto a = out.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = out.find_last_not_of(" \t\r\n");
    return out.substr(a, b - a + 1);
}

std::string slugName(std::string_view s) {
    std::string out;
    bool gap = false;
    for (const char c : asciiName(s)) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            gap = !out.empty();
            continue;
        }
        if (gap) out += '_';
        gap = false;
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out.empty() ? std::string("station") : out;
}

std::pair<double, double> polygonOrigin(const std::vector<std::pair<double, double>>& ringLonLat) {
    double latSum = 0.0;
    for (const auto& p : ringLonLat) latSum += p.second;
    const double latM = latSum / static_cast<double>(ringLonLat.size());
    const double k = std::cos(latM * kPi / 180.0);
    std::vector<V> ring;
    for (const auto& [lon, lat] : ringLonLat) ring.push_back({lon * k, lat});
    const V c = ringAreaCentroid(ring);
    return {c.y, c.x / k};
}

OsmBoxes osmBoxes(const std::vector<std::pair<double, double>>& ringLonLat) {
    double s = 90.0, w = 180.0, n = -90.0, e = -180.0;
    for (const auto& [lon, lat] : ringLonLat) {
        s = std::min(s, lat);
        n = std::max(n, lat);
        w = std::min(w, lon);
        e = std::max(e, lon);
    }
    constexpr double margin = 300.0;
    const double lat0 = (s + n) / 2;
    const double dlat = margin / 110540.0, dlon = margin / (111320.0 * std::cos(lat0 * kPi / 180.0));
    const double k = kStationSearch / margin;
    return {{s - dlat, w - dlon, n + dlat, e + dlon}, {s - dlat * k, w - dlon * k, n + dlat * k, e + dlon * k}};
}

std::string overpassQuery(const std::vector<std::pair<double, double>>& ringLonLat) {
    const OsmBoxes bx = osmBoxes(ringLonLat);
    const double s = bx.area.south, w = bx.area.west, n = bx.area.north, e = bx.area.east;
    const std::string b = std::format("({:.6f},{:.6f},{:.6f},{:.6f})", s, w, n, e);
    const std::string wide = std::format("({:.6f},{:.6f},{:.6f},{:.6f})", bx.stations.south, bx.stations.west, bx.stations.north, bx.stations.east);
    return "[out:json][timeout:180];(" + std::format("way[\"railway\"=\"rail\"]{0};node[\"railway\"~\"^(switch|buffer_stop|signal|"
           "level_crossing|crossing|railway_crossing|derail|milestone)$\"]{0};"
           "way[\"railway\"=\"platform\"]{0};way[\"public_transport\"=\"platform\"][\"train\"=\"yes\"]{0};rel[\"railway\"=\"platform\"]{0};"
           "way[\"building\"]{0};way[\"highway\"]{0};nwr[\"landuse\"]{0};nwr[\"natural\"~\"^(wood|water|wetland|beach)$\"]{0};"
           "nwr[\"leisure\"]{0};node[\"natural\"=\"tree\"]{0};way[\"barrier\"~\"^(fence|wall|hedge)$\"]{0};"
           ");out body;>;out skel qt;node[\"railway\"~\"^(station|halt)$\"]{1};out body;",
           b, wide);
}

GeneratorResult generateStation(const OsmData& data, const GeneratorInput& input) {
    if (input.ringLonLat.size() < 3) {
        GeneratorResult r;
        r.warnings.push_back("polygon needs at least 3 points");
        return r;
    }
    Generator gen(data, input);
    return gen.run();
}

} // namespace te::osm
