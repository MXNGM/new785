#include "vegetation.hpp"

#include "te/world/connector.hpp"

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace game {

namespace {

using te::world::Point2;

constexpr double kIndexCell = 32.0;
constexpr double kMaxScatterDensity = 2500.0;
constexpr double kTreeDensityScale = 10.0;
constexpr double kOpenZoneMax = 50.0;
constexpr double kFieldBushScale = 20.0;
constexpr double kGrassFadeStart = 0.45;
constexpr double kGrassCell = 2.2;   // one 2 m grass patch per cell [m]
constexpr double kGrassMargin = 1.0; // patch half-width past the ballast edge (kTrackHalf), roads and walls [m]
constexpr double kTrackHalf = 3.5; // track axis to the edge of the ballast and a bit [m]

te::u32 mix(te::u32 h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

double unit(te::u32 h) { return static_cast<double>(h & 0xffffffu) / 16777216.0; }

struct Piece {
    glm::dvec2 a, b;
    double pad;
};

double distance(const Piece& p, const glm::dvec2& q) {
    const glm::dvec2 ab = p.b - p.a;
    const double len2 = glm::dot(ab, ab);
    const double t = len2 > 1e-12 ? std::clamp(glm::dot(q - p.a, ab) / len2, 0.0, 1.0) : 0.0;
    return glm::length(q - (p.a + ab * t)) - p.pad;
}

class PieceIndex {
public:
    void add(const glm::dvec2& a, const glm::dvec2& b, double pad) {
        const auto id = static_cast<te::u32>(m_pieces.size());
        m_pieces.push_back({a, b, pad});
        m_maxPad = std::max(m_maxPad, pad);
        for (auto ix = cell(std::min(a.x, b.x)); ix <= cell(std::max(a.x, b.x)); ++ix)
            for (auto iz = cell(std::min(a.y, b.y)); iz <= cell(std::max(a.y, b.y)); ++iz) m_cells[key(ix, iz)].push_back(id);
    }
    // min(distance - pad) over pieces near q, or `reach` when none is closer.
    [[nodiscard]] double clearance(const glm::dvec2& q, double reach) const {
        const double r = reach + m_maxPad;
        double best = reach;
        for (auto ix = cell(q.x - r); ix <= cell(q.x + r); ++ix) {
            for (auto iz = cell(q.y - r); iz <= cell(q.y + r); ++iz) {
                const auto it = m_cells.find(key(ix, iz));
                if (it == m_cells.end()) continue;
                for (const te::u32 id : it->second) best = std::min(best, distance(m_pieces[id], q));
            }
        }
        return best;
    }

private:
    static std::int64_t cell(double v) { return static_cast<std::int64_t>(std::floor(v / kIndexCell)); }
    static std::int64_t key(std::int64_t ix, std::int64_t iz) { return ix * 0x100000 + iz; }
    std::vector<Piece> m_pieces;
    std::unordered_map<std::int64_t, std::vector<te::u32>> m_cells;
    double m_maxPad = 0.0;
};

} // namespace

namespace {


struct ScatterParams {
    double densityScale = 1.0;
    te::u32 salt = 0;
    double marginScale = 1.0;
    double minMargin = 1.5;
    double maxZoneDensity = 1e9;
    int variant = -1;
    int variants = te::world::kTreeVariants;
};

} // namespace

// Everything vegetation keeps clear of, indexed once per station.
struct VegetationObstacles {
    PieceIndex tracks, roads, walls;
    std::vector<std::vector<Point2>> buildings, ground;
    std::unordered_map<std::int64_t, std::vector<te::u32>> buildingCells;
    std::unordered_set<std::int64_t> bare; // 1 m paint cells of sand, stone or asphalt
    static std::int64_t paintKey(std::int64_t x, std::int64_t z) { return x * 0x100000 + z; }
    double gx0 = -1e18, gx1 = 1e18, gz0 = -1e18, gz1 = 1e18; // ground bounds (zones are cut to them)

    static std::int64_t cellOf(double v) { return static_cast<std::int64_t>(std::floor(v / kIndexCell)); }

    void build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
               std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors);
    [[nodiscard]] bool inBuilding(const glm::dvec2& q) const {
        const auto it = buildingCells.find(cellOf(q.x) * 0x100000 + cellOf(q.y));
        if (it == buildingCells.end()) return false;
        return std::any_of(it->second.begin(), it->second.end(),
                           [&](te::u32 bi) { return te::world::pointInPolygon(buildings[bi], q.x, q.y); });
    }
    // On the station ground itself (not its bounding box): nothing grows behind the last buildings.
    [[nodiscard]] bool onGround(const glm::dvec2& q) const {
        if (ground.empty()) return true;
        if (q.x < gx0 || q.x > gx1 || q.y < gz0 || q.y > gz1) return false;
        return std::any_of(ground.begin(), ground.end(), [&](const auto& g) { return te::world::pointInPolygon(g, q.x, q.y); });
    }
    [[nodiscard]] bool clear(const glm::dvec2& q, double margin) const {
        return tracks.clearance(q, margin) >= margin && roads.clearance(q, margin) >= margin * 0.5 &&
               walls.clearance(q, margin) >= margin * 0.5 && !inBuilding(q) &&
               (bare.empty() || !bare.contains(paintKey(static_cast<std::int64_t>(std::floor(q.x)), static_cast<std::int64_t>(std::floor(q.y)))));
    }
};

namespace {

struct Box {
    double x0, z0, x1, z1;
    [[nodiscard]] bool contains(const glm::dvec2& q) const { return q.x >= x0 && q.x <= x1 && q.y >= z0 && q.y <= z1; }
};

std::vector<Box> zoneBoxes(std::span<const te::world::VegetationZone> zones) {
    std::vector<Box> boxes;
    boxes.reserve(zones.size());
    for (const te::world::VegetationZone& z : zones) {
        Box b{1e18, 1e18, -1e18, -1e18};
        for (const Point2& p : z.points) b = {std::min(b.x0, p.x), std::min(b.z0, p.z), std::max(b.x1, p.x), std::max(b.z1, p.z)};
        boxes.push_back(b);
    }
    return boxes;
}

void scatter(const VegetationObstacles& obs, std::span<const te::world::VegetationZone> zones, std::span<const Box> boxes, const Box& clip,
             const ScatterParams& sp, std::vector<te::world::Tree>& out) {
    const double gx0 = std::max(obs.gx0, clip.x0), gx1 = std::min(obs.gx1, clip.x1);
    const double gz0 = std::max(obs.gz0, clip.z0), gz1 = std::min(obs.gz1, clip.z1);
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (boxes[i].x1 >= gx0 && boxes[i].x0 <= gx1 && boxes[i].z1 >= gz0 && boxes[i].z0 <= gz1) near.push_back(i);
    }
    for (std::size_t ni = 0; ni < near.size(); ++ni) {
        const std::size_t zi = near[ni];
        const te::world::VegetationZone& zone = zones[zi];
        if (zone.density <= 0.0 || zone.density > sp.maxZoneDensity || zone.points.size() < 3) continue;
        const double cell = 100.0 / std::sqrt(std::min(zone.density * sp.densityScale, kMaxScatterDensity));
        const double margin = std::clamp(cell * 0.25, sp.minMargin, 8.0 * sp.marginScale) * sp.marginScale;
        const auto cellBits = static_cast<te::u32>(std::lround(cell * 16.0)) ^ sp.salt;
        double x0 = zone.points[0].x, x1 = x0, z0 = zone.points[0].z, z1 = z0;
        for (const Point2& p : zone.points) {
            x0 = std::min(x0, p.x);
            x1 = std::max(x1, p.x);
            z0 = std::min(z0, p.z);
            z1 = std::max(z1, p.z);
        }
        x0 = std::max(x0, gx0);
        x1 = std::min(x1, gx1);
        z0 = std::max(z0, gz0);
        z1 = std::min(z1, gz1);
        if (x0 > x1 || z0 > z1) continue;
        for (auto iz = static_cast<std::int64_t>(std::floor(z0 / cell)); iz <= static_cast<std::int64_t>(std::floor(z1 / cell)); ++iz) {
            for (auto ix = static_cast<std::int64_t>(std::floor(x0 / cell)); ix <= static_cast<std::int64_t>(std::floor(x1 / cell)); ++ix) {
                const te::u32 h = mix(static_cast<te::u32>(ix) * 73856093u ^ static_cast<te::u32>(iz) * 19349663u ^ cellBits * 83492791u);
                const te::u32 h2 = mix(h ^ 0x9e3779b9u);
                const glm::dvec2 q((static_cast<double>(ix) + unit(h)) * cell, (static_cast<double>(iz) + unit(h2)) * cell);
                if (q.x < clip.x0 || q.x >= clip.x1 || q.y < clip.z0 || q.y >= clip.z1) continue;
                if (!obs.onGround(q) || !te::world::pointInPolygon(zone.points, q.x, q.y)) continue;
                bool later = false;
                for (std::size_t nj = ni + 1; nj < near.size() && !later; ++nj)
                    later = boxes[near[nj]].contains(q) && te::world::pointInPolygon(zones[near[nj]].points, q.x, q.y);
                if (later) continue;
                if (!obs.clear(q, margin)) continue;
                out.push_back({q.x, q.y, static_cast<te::u8>(sp.variant >= 0 ? sp.variant : static_cast<int>(mix(h2) % static_cast<te::u32>(sp.variants)))});
            }
        }
    }
}

constexpr Box kEverywhere{-1e18, -1e18, 1e18, 1e18};
constexpr ScatterParams kTreeParams{.densityScale = kTreeDensityScale, .variants = 2};
constexpr ScatterParams kBushParams{.densityScale = kFieldBushScale, .salt = 0x5bd1e995u, .marginScale = 0.5, .minMargin = 2.2,
                                    .maxZoneDensity = kOpenZoneMax, .variant = 2};

} // namespace

void VegetationObstacles::build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                                std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors) {
    for (const te::world::PaintCell& c : scenery.paint) {
        if (c.material != 2) bare.insert(paintKey(c.x, c.z));
    }
    for (const auto& seg : track.segments()) {
        const double len = seg.curve.length();
        const int n = std::max(1, static_cast<int>(std::ceil(len / 10.0)));
        glm::dvec3 prev = seg.curve.position(0.0);
        for (int k = 1; k <= n; ++k) {
            const glm::dvec3 p = seg.curve.position(len * k / n);
            tracks.add({prev.x, prev.z}, {p.x, p.z}, kTrackHalf);
            prev = p;
        }
    }
    for (const auto& p : platforms) tracks.add({p.x0, p.z0}, {p.x1, p.z1}, p.width * 0.5);
    for (const te::world::Connector& c : connectors) {
        glm::dvec3 outer(0.0), dir(0.0);
        int used = 0;
        for (int t = 0; t < c.tracks && t < 2; ++t) {
            const te::rail::EndRef e = c.ends[static_cast<std::size_t>(t)];
            if (e.segment >= track.segments().size()) continue;
            outer += track.endPosition(e);
            dir += te::rail::outwardDirection(track.segment(e.segment), e.end);
            ++used;
        }
        dir.y = 0.0;
        if (used == 0 || glm::length(dir) < 1e-6) continue;
        outer /= static_cast<double>(used);
        dir = glm::normalize(dir);
        const glm::dvec3 far = outer - dir * te::world::kConnectorLength;
        tracks.add({outer.x, outer.z}, {far.x, far.z}, std::max(kTrackHalf, te::world::kConnectorStripWidth * 0.5 + 1.0));
    }
    for (const te::world::Road& r : scenery.roads)
        for (std::size_t i = 0; i + 1 < r.points.size(); ++i)
            roads.add({r.points[i].x, r.points[i].z}, {r.points[i + 1].x, r.points[i + 1].z}, r.width * 0.5);
    for (std::size_t bi = 0; bi < scenery.buildings.size(); ++bi) {
        const auto& pts = scenery.buildings[bi].points;
        buildings.push_back(pts);
        if (pts.empty()) continue;
        double x0 = pts[0].x, x1 = x0, z0 = pts[0].z, z1 = z0;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            const Point2& a = pts[i];
            const Point2& b = pts[(i + 1) % pts.size()];
            walls.add({a.x, a.z}, {b.x, b.z}, 0.0);
            x0 = std::min(x0, a.x);
            x1 = std::max(x1, a.x);
            z0 = std::min(z0, a.z);
            z1 = std::max(z1, a.z);
        }
        for (auto ix = cellOf(x0); ix <= cellOf(x1); ++ix)
            for (auto iz = cellOf(z0); iz <= cellOf(z1); ++iz) buildingCells[ix * 0x100000 + iz].push_back(static_cast<te::u32>(bi));
    }
    if (!scenery.ground.empty()) {
        gx0 = gz0 = 1e18;
        gx1 = gz1 = -1e18;
        for (const te::world::GroundPolygon& g : scenery.ground) {
            ground.push_back(g.points);
            for (const Point2& p : g.points) {
                gx0 = std::min(gx0, p.x);
                gx1 = std::max(gx1, p.x);
                gz0 = std::min(gz0, p.z);
                gz1 = std::max(gz1, p.z);
            }
        }
    }
}

static void grassQuery(const VegetationObstacles& o, double x, double z, double radius, std::vector<te::world::Tree>& out) {
    const double x0 = std::max(x - radius, o.gx0), x1 = std::min(x + radius, o.gx1);
    const double z0 = std::max(z - radius, o.gz0), z1 = std::min(z + radius, o.gz1);
    if (x0 > x1 || z0 > z1) return;
    const auto cellBits = static_cast<te::u32>(std::lround(kGrassCell * 16.0)) ^ 0x27d4eb2fu;
    for (auto iz = static_cast<std::int64_t>(std::floor(z0 / kGrassCell)); iz <= static_cast<std::int64_t>(std::floor(z1 / kGrassCell)); ++iz) {
        for (auto ix = static_cast<std::int64_t>(std::floor(x0 / kGrassCell)); ix <= static_cast<std::int64_t>(std::floor(x1 / kGrassCell)); ++ix) {
            const te::u32 h = mix(static_cast<te::u32>(ix) * 73856093u ^ static_cast<te::u32>(iz) * 19349663u ^ cellBits * 83492791u);
            const te::u32 h2 = mix(h ^ 0x9e3779b9u);
            const glm::dvec2 q((static_cast<double>(ix) + unit(h)) * kGrassCell, (static_cast<double>(iz) + unit(h2)) * kGrassCell);
            const double dx = q.x - x, dz = q.y - z;
            const double d2 = dx * dx + dz * dz;
            if (d2 > radius * radius) continue;
            const double fade = (std::sqrt(d2) - radius * kGrassFadeStart) / (radius * (1.0 - kGrassFadeStart));
            if (fade > 0.0 && unit(mix(h2 ^ 0x85ebca6bu)) < fade) continue;
            if (!o.onGround(q) || !o.clear(q, kGrassMargin)) continue;
            out.push_back({q.x, q.y, static_cast<te::u8>(te::world::kGrassVariant)});
        }
    }
}

std::vector<te::world::Tree> zoneTrees(std::span<const te::world::VegetationZone> zones, const te::world::Scenery& scenery,
                                       const te::rail::TrackNetwork& track, std::span<const te::world::PlatformPiece> platforms,
                                       std::span<const te::world::Connector> connectors) {
    std::vector<te::world::Tree> out;
    if (zones.empty()) return out;
    VegetationObstacles obs;
    obs.build(scenery, track, platforms, connectors);
    scatter(obs, zones, zoneBoxes(zones), kEverywhere, kTreeParams, out);
    return out;
}

std::vector<te::world::Tree> zoneBushes(std::span<const te::world::VegetationZone> zones, const te::world::Scenery& scenery,
                                        const te::rail::TrackNetwork& track, std::span<const te::world::PlatformPiece> platforms,
                                        std::span<const te::world::Connector> connectors) {
    std::vector<te::world::Tree> out;
    if (zones.empty()) return out;
    VegetationObstacles obs;
    obs.build(scenery, track, platforms, connectors);
    scatter(obs, zones, zoneBoxes(zones), kEverywhere, kBushParams, out);
    return out;
}

struct VegetationField::Data {
    VegetationObstacles obs;
    std::vector<te::world::VegetationZone> zones;
    std::vector<Box> boxes;
};

VegetationField::VegetationField() = default;
VegetationField::~VegetationField() = default;

void VegetationField::build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                            std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors) {
    m_data = std::make_shared<Data>();
    m_data->obs.build(scenery, track, platforms, connectors);
    m_data->zones = scenery.zones;
    m_data->boxes = zoneBoxes(m_data->zones);
}

void VegetationField::trees(double x0, double z0, double x1, double z1, std::vector<te::world::Tree>& out) const {
    if (!m_data || m_data->zones.empty()) return;
    const Box clip{x0, z0, x1, z1};
    scatter(m_data->obs, m_data->zones, m_data->boxes, clip, kTreeParams, out);
    scatter(m_data->obs, m_data->zones, m_data->boxes, clip, kBushParams, out);
}

void VegetationField::grass(double x, double z, double radius, std::vector<te::world::Tree>& out) const {
    out.clear();
    if (m_data && !m_data->obs.ground.empty()) grassQuery(m_data->obs, x, z, radius, out);
}

GrassField::GrassField() = default;
GrassField::~GrassField() = default;

void GrassField::use(std::shared_ptr<const VegetationField> field) {
    m_obs.reset();
    m_field = std::move(field);
}

void GrassField::build(const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                       std::span<const te::world::PlatformPiece> platforms, std::span<const te::world::Connector> connectors) {
    m_obs.reset();
    m_field.reset();
    if (scenery.ground.empty()) return;
    m_obs = std::make_unique<VegetationObstacles>();
    m_obs->build(scenery, track, platforms, connectors);
}

void GrassField::query(double x, double z, double radius, std::vector<te::world::Tree>& out) const {
    out.clear();
    if (m_field) m_field->grass(x, z, radius, out);
    else if (m_obs) grassQuery(*m_obs, x, z, radius, out);
}

} // namespace game
