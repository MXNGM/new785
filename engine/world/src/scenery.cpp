#include "te/world/scenery.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace te::world {

namespace {

double cross(const Point2& a, const Point2& b, const Point2& c) noexcept {
    return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
}

bool samePoint(const Point2& a, const Point2& b) noexcept { return a.x == b.x && a.z == b.z; }

bool insideOrOn(const Point2& p, const Point2& a, const Point2& b, const Point2& c) noexcept {
    return cross(a, b, p) >= 0.0 && cross(b, c, p) >= 0.0 && cross(c, a, p) >= 0.0;
}

} // namespace

double polygonArea(std::span<const Point2> polygon) noexcept {
    double sum = 0.0;
    for (usize i = 0; i < polygon.size(); ++i) {
        const Point2& a = polygon[i];
        const Point2& b = polygon[(i + 1) % polygon.size()];
        sum += a.x * b.z - b.x * a.z;
    }
    return sum * 0.5;
}

namespace {
double polylineDistance(std::span<const Point2> pts, double x, double z, bool closed) noexcept {
    double best = std::numeric_limits<double>::max();
    const usize n = pts.size();
    for (usize i = 0; i + (closed ? 0 : 1) < n; ++i) {
        const Point2& a = pts[i];
        const Point2& b = pts[(i + 1) % n];
        const double abx = b.x - a.x, abz = b.z - a.z;
        const double len2 = abx * abx + abz * abz;
        const double t = len2 > 1e-12 ? std::clamp(((x - a.x) * abx + (z - a.z) * abz) / len2, 0.0, 1.0) : 0.0;
        best = std::min(best, std::hypot(x - (a.x + abx * t), z - (a.z + abz * t)));
    }
    return best;
}
} // namespace

ObjectPick pickObject(std::span<const Road> roads, std::span<const Building> buildings, std::span<const Tree> trees, double x,
                      double z) noexcept {
    ObjectPick pick;
    double best = 2.0;
    for (usize i = 0; i < trees.size(); ++i) {
        const double d = std::hypot(trees[i].x - x, trees[i].z - z);
        if (d < best) {
            best = d;
            pick = {ObjectKind::Tree, i};
        }
    }
    if (pick.kind != ObjectKind::None) return pick;
    best = 1.0;
    for (usize i = 0; i < buildings.size(); ++i) {
        const auto& pts = buildings[i].points;
        if (pts.size() < 3) continue;
        const double d = pointInPolygon(pts, x, z) ? 0.0 : polylineDistance(pts, x, z, true);
        if (d < best || (d == 0.0 && pick.kind == ObjectKind::None)) {
            best = d;
            pick = {ObjectKind::Building, i};
        }
    }
    if (pick.kind != ObjectKind::None) return pick;
    best = std::numeric_limits<double>::max();
    for (usize i = 0; i < roads.size(); ++i) {
        if (roads[i].points.size() < 2) continue;
        const double d = polylineDistance(roads[i].points, x, z, false) - roads[i].width * 0.5;
        if (d < 1.0 && d < best) {
            best = d;
            pick = {ObjectKind::Road, i};
        }
    }
    return pick;
}

void transformPoints(std::vector<Point2>& points, double dx, double dz, double angleDeg) noexcept {
    if (points.empty()) return;
    double cx = 0.0, cz = 0.0;
    for (const Point2& p : points) {
        cx += p.x;
        cz += p.z;
    }
    cx /= static_cast<double>(points.size());
    cz /= static_cast<double>(points.size());
    const double a = angleDeg * 0.017453292519943295, c = std::cos(a), s = std::sin(a);
    for (Point2& p : points) {
        const double rx = p.x - cx, rz = p.z - cz;
        p = {cx + rx * c - rz * s + dx, cz + rx * s + rz * c + dz};
    }
}

usize paintStroke(std::vector<PaintCell>& paint, std::span<const Point2> points, double radius, u8 material) {
    if (points.empty() || material > kPaintMaterials) return 0;
    radius = std::clamp(radius, 0.5, kPaintMaxRadius);
    std::map<std::pair<i32, i32>, u8> cells;
    for (const PaintCell& c : paint) cells[{c.z, c.x}] = c.material;
    usize changed = 0;
    auto dab = [&](double px, double pz) {
        const i32 x0 = static_cast<i32>(std::floor(px - radius)), x1 = static_cast<i32>(std::floor(px + radius));
        const i32 z0 = static_cast<i32>(std::floor(pz - radius)), z1 = static_cast<i32>(std::floor(pz + radius));
        for (i32 z = std::max(z0, -32768); z <= std::min(z1, 32767); ++z) {
            for (i32 x = std::max(x0, -32768); x <= std::min(x1, 32767); ++x) {
                if (std::hypot(x + 0.5 - px, z + 0.5 - pz) > radius) continue;
                auto it = cells.find({z, x});
                if (material == 0) {
                    if (it != cells.end()) {
                        cells.erase(it);
                        ++changed;
                    }
                } else if (it == cells.end() || it->second != material) {
                    cells[{z, x}] = material;
                    ++changed;
                }
            }
        }
    };
    dab(points[0].x, points[0].z);
    for (usize i = 1; i < points.size(); ++i) {
        const double len = std::hypot(points[i].x - points[i - 1].x, points[i].z - points[i - 1].z);
        const int steps = std::min(2000, static_cast<int>(std::ceil(len / (radius * 0.5))));
        for (int k = 1; k <= steps; ++k) {
            const double t = static_cast<double>(k) / steps;
            dab(points[i - 1].x + (points[i].x - points[i - 1].x) * t, points[i - 1].z + (points[i].z - points[i - 1].z) * t);
        }
    }
    if (changed == 0) return 0;
    paint.clear();
    paint.reserve(cells.size());
    for (const auto& [key, m] : cells) paint.push_back({static_cast<i16>(key.second), static_cast<i16>(key.first), m});
    return changed;
}

bool pointInPolygon(std::span<const Point2> polygon, double x, double z) noexcept {
    bool in = false;
    for (usize i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const Point2& a = polygon[i];
        const Point2& b = polygon[j];
        if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) in = !in;
    }
    return in;
}

std::vector<u32> triangulatePolygon(std::span<const Point2> polygon) {
    std::vector<u32> out;
    if (polygon.size() < 3) return out;
    std::vector<u32> ring(polygon.size());
    for (usize i = 0; i < ring.size(); ++i) ring[i] = static_cast<u32>(i);
    if (polygonArea(polygon) < 0.0) std::reverse(ring.begin(), ring.end());
    out.reserve((polygon.size() - 2) * 3);

    usize i = 0;
    usize misses = 0;
    while (ring.size() > 3 && misses < ring.size()) {
        const usize m = ring.size();
        i %= m;
        const u32 ip = ring[(i + m - 1) % m];
        const u32 ic = ring[i];
        const u32 in = ring[(i + 1) % m];
        const Point2& a = polygon[ip];
        const Point2& b = polygon[ic];
        const Point2& c = polygon[in];
        const double turn = cross(a, b, c);
        const double scale = std::max(std::abs(b.x - a.x) + std::abs(b.z - a.z), std::abs(c.x - b.x) + std::abs(c.z - b.z));
        if (std::abs(turn) <= 1e-12 * scale * scale) {
            ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(i));
            misses = 0;
            continue;
        }
        bool ear = turn > 0.0;
        for (usize k = 0; ear && k < m; ++k) {
            const u32 v = ring[k];
            if (v == ip || v == ic || v == in) continue;
            const Point2& p = polygon[v];
            if (samePoint(p, a) || samePoint(p, b) || samePoint(p, c)) continue;
            if (insideOrOn(p, a, b, c)) ear = false;
        }
        if (ear) {
            out.insert(out.end(), {ip, ic, in});
            ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(i));
            misses = 0;
        } else {
            ++i;
            ++misses;
        }
    }
    if (ring.size() == 3 && cross(polygon[ring[0]], polygon[ring[1]], polygon[ring[2]]) > 0.0) {
        out.insert(out.end(), {ring[0], ring[1], ring[2]});
    }
    return out;
}

} // namespace te::world
