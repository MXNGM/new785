#include "scenery_visuals.hpp"

#include "scenery_textures.hpp"
#include "terrain_height.hpp"
#include "tree_impostor.hpp"
#include "tree_models.hpp"

#include "te/assets/texture_data.hpp"
#include "te/core/building_tints.hpp"
#include "te/core/log.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <sstream>
#include <limits>
#include <map>
#include <unordered_map>
#include <string>
#include <utility>

namespace game {
namespace {
using te::i64;
using te::u32;
using te::u8;
using te::render::MeshData;
using te::render::MeshVertex;
using te::world::Point2;

// Heights relative to the ground (y = 0): grass a bit below the editor grid, connector strips and roads above it.
constexpr double kGroundY = -0.02;
constexpr double kStripY = 0.015; // 3.5 cm over the grass: 1 cm z-fought far away
constexpr double kRoadY = 0.03; // + layer: wider roads lie over narrower ones, so crossings never z-fight
constexpr double kTerrainSink = 0.08; // terrain grass under paint and roads: slopes bend their quads off the grid triangles
constexpr double kPaintY = -0.005; // painted ground: over the grass, under connector strips and roads
constexpr double kSurroundY = -0.3;         // grass around the station tile
constexpr double kSurroundMargin = 600.0;   // [m]
constexpr double kChunkSize = 256.0;
constexpr double kBuildingLodDistance = 600.0; // chunks farther than this draw buildings in flat palette colours
constexpr double kUvCell = 64.0;     // grass UV restarts every cell (half-float UVs stay precise)
constexpr double kUvPerMeter = 0.25; // grass texture repeats every 4 m
constexpr double kTreeDistanceScale = 0.5;
constexpr double kImpostorDistance = 200.0; // grid cells farther than this draw impostors
constexpr double kImpostorDistanceScale = 0.8;
constexpr double kCarpetCell = 32.0;
constexpr double kFarForestDensity = 50.0; // ASSUMPTION: zones denser than this read as forest from afar
constexpr double kFarForestHeight = 9.0;       // canopy blocks on this grid where trees stand
constexpr double kTreeCell = 128.0;
constexpr double kGrassCell = 32.0;     // grass patches: small cells, so only the ones in view are drawn
constexpr double kGrassDistance = 200.0;
constexpr std::size_t kImpostorsPerKind = 2;
constexpr u32 kTreeSeed = 785; // fixed: the same trees on every load
constexpr double kTwoPi = 6.283185307179586;

// One texel per colour: trees, walls and roofs share one material and one texture.
enum PaletteEntry : int { kTrunk, kCrown0, kCrown1, kCrown2, kWall0, kRoof = kWall0 + 4, kAsphalt, kGravel, kConcrete, kPost, kPaletteSize = 16 };
constexpr std::array<std::array<u8, 3>, 13> kPaletteColors{{
    {92, 70, 52},    // trunk
    {88, 128, 52},   // deciduous crown
    {46, 82, 46},    // conifer crown
    {110, 140, 60},  // small tree crown
    {214, 206, 190}, // walls
    {200, 196, 186},
    {222, 214, 200},
    {206, 200, 194},
    {104, 98, 94},   // roof
    {66, 66, 68},    // asphalt
    {128, 124, 104}, // connector strip
    {150, 147, 138}, // concrete fence panels
    {78, 84, 80},    // fence posts
}};

// Wire mesh fence: 16 x 16 texels, diagonal wires on a transparent background (alpha-tested).
te::assets::TextureData fenceMeshTexture() {
    te::assets::TextureData tex;
    tex.format = te::rhi::Format::RGBA8_SRGB;
    tex.width = 16;
    tex.height = 16;
    std::vector<u8> px(16 * 16 * 4, 0);
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 16; ++x) {
            const bool wire = (x + y) % 8 == 0 || (x + 16 - y) % 8 == 0 || y == 0;
            u8* p = &px[(y * 16 + x) * 4];
            p[0] = 96;
            p[1] = 104;
            p[2] = 100;
            p[3] = wire ? 255 : 0;
        }
    }
    tex.mips.push_back(std::move(px));
    return tex;
}

// Ground paint textures, 32 x 32 (8 texels per metre at kUvPerMeter): base colour, per-texel noise, darker grains.
te::assets::TextureData paintTexture(u8 r, u8 g, u8 b, int noise, int grainEvery, int grainDark, u32 seed, int rowEvery = 0, int rowDark = 0) {
    constexpr u32 n = 32;
    te::assets::TextureData tex;
    tex.format = te::rhi::Format::RGBA8_SRGB;
    tex.width = n;
    tex.height = n;
    std::vector<u8> px(n * n * 4);
    for (u32 y = 0; y < n; ++y) {
        for (u32 x = 0; x < n; ++x) {
            u32 h = (x * 73856093u) ^ (y * 19349663u) ^ seed;
            h ^= h >> 13;
            h *= 0x5bd1e995u;
            h ^= h >> 15;
            int d = static_cast<int>(h % static_cast<u32>(2 * noise + 1)) - noise;
            if (grainEvery > 0 && (h >> 8) % static_cast<u32>(grainEvery) == 0) d -= grainDark;
            if (rowEvery > 0 && x % static_cast<u32>(rowEvery) == 0) d -= rowDark;
            u8* p = &px[(y * n + x) * 4];
            p[0] = static_cast<u8>(std::clamp(r + d, 0, 255));
            p[1] = static_cast<u8>(std::clamp(g + d, 0, 255));
            p[2] = static_cast<u8>(std::clamp(b + d, 0, 255));
            p[3] = 255;
        }
    }
    tex.mips.push_back(std::move(px));
    for (u32 size = n / 2; size >= 1; size /= 2) {
        const std::vector<u8>& prev = tex.mips.back();
        std::vector<u8> next(size * size * 4);
        for (u32 y = 0; y < size; ++y) {
            for (u32 x = 0; x < size; ++x) {
                for (u32 c = 0; c < 4; ++c) {
                    const u32 w = size * 2;
                    const u32 sum = prev[((y * 2) * w + x * 2) * 4 + c] + prev[((y * 2) * w + x * 2 + 1) * 4 + c] +
                                    prev[((y * 2 + 1) * w + x * 2) * 4 + c] + prev[((y * 2 + 1) * w + x * 2 + 1) * 4 + c];
                    next[(y * size + x) * 4 + c] = static_cast<u8>(sum / 4);
                }
            }
        }
        tex.mips.push_back(std::move(next));
    }
    return tex;
}

constexpr double kMeshFenceHeight = 1.6;
constexpr double kConcreteFenceHeight = 2.0;
constexpr double kFencePostSpacing = 2.5;
constexpr double kFenceDistanceScale = 0.35; // fence models fade out sooner than buildings
constexpr double kFenceMeshUvPerMeter = 2.0; // one texture tile per 0.5 m

glm::vec2 paletteUv(int entry) { return {(static_cast<float>(entry) + 0.5f) / static_cast<float>(kPaletteSize), 0.5f}; }

te::assets::TextureData paletteTexture() {
    te::assets::TextureData tex;
    tex.format = te::rhi::Format::RGBA8_SRGB;
    tex.width = static_cast<u32>(kPaletteSize);
    tex.height = 1;
    std::vector<u8> px(static_cast<std::size_t>(kPaletteSize) * 4, 255);
    for (std::size_t i = 0; i < kPaletteColors.size(); ++i) {
        for (std::size_t c = 0; c < 3; ++c) px[i * 4 + c] = kPaletteColors[i][c];
    }
    tex.mips.push_back(std::move(px));
    return tex;
}

u32 hashPoint(double x, double z) {
    auto h = static_cast<u32>(static_cast<i64>(std::floor(x * 100.0)) * 73856093) ^
             static_cast<u32>(static_cast<i64>(std::floor(z * 100.0)) * 19349663);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float unit(u32 h) { return static_cast<float>(h & 0xffffu) / 65536.f; }

// Flat-shaded triangle; the winding follows `normal`.
void addTriangle(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 normal, glm::vec2 ua, glm::vec2 ub,
                 glm::vec2 uc) {
    if (glm::dot(glm::cross(b - a, c - a), normal) < 0.f) {
        std::swap(b, c);
        std::swap(ub, uc);
    }
    const auto base = static_cast<u32>(m.vertices.size());
    m.vertices.push_back({a, normal, ua});
    m.vertices.push_back({b, normal, ub});
    m.vertices.push_back({c, normal, uc});
    m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
}

// Triangle with the normal from its corners, turned to face `outward`.
void addFace(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 outward, glm::vec2 uv) {
    glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    if (glm::dot(n, outward) < 0.f) n = -n;
    addTriangle(m, a, b, c, n, uv, uv, uv);
}

glm::vec3 ring(float r, float y, int k, int sides) {
    const float a = static_cast<float>(kTwoPi) * static_cast<float>(k) / static_cast<float>(sides);
    return {r * std::cos(a), y, r * std::sin(a)};
}

// Side of a frustum (r1 = 0: cone) around the y axis.
void addFrustum(MeshData& m, float r0, float y0, float r1, float y1, int sides, glm::vec2 uv) {
    for (int k = 0; k < sides; ++k) {
        const glm::vec3 a0 = ring(r0, y0, k, sides);
        const glm::vec3 b0 = ring(r0, y0, k + 1, sides);
        const glm::vec3 a1 = ring(r1, y1, k, sides);
        const glm::vec3 b1 = ring(r1, y1, k + 1, sides);
        const glm::vec3 out = ring(1.f, 0.f, k, sides) + ring(1.f, 0.f, k + 1, sides);
        if (r0 > 0.f) addFace(m, a0, b0, a1, out, uv);
        if (r1 > 0.f) addFace(m, b0, b1, a1, out, uv);
    }
}

void addCap(MeshData& m, float r, float y, int sides, float facing, glm::vec2 uv) {
    const glm::vec3 c(0.f, y, 0.f);
    for (int k = 0; k < sides; ++k) addFace(m, c, ring(r, y, k, sides), ring(r, y, k + 1, sides), {0.f, facing, 0.f}, uv);
}

MeshData treeMesh(int variant) {
    MeshData m;
    const glm::vec2 trunk = paletteUv(kTrunk);
    const glm::vec2 crown = paletteUv(kCrown0 + variant);
    if (variant == 0) { // deciduous
        addFrustum(m, 0.25f, 0.f, 0.18f, 2.6f, 6, trunk);
        addCap(m, 1.2f, 2.2f, 7, -1.f, crown);
        addFrustum(m, 1.2f, 2.2f, 3.0f, 4.8f, 7, crown);
        addFrustum(m, 3.0f, 4.8f, 0.f, 8.5f, 7, crown);
    } else if (variant == 1) { // conifer
        addFrustum(m, 0.22f, 0.f, 0.15f, 1.6f, 6, trunk);
        addCap(m, 2.4f, 1.2f, 8, -1.f, crown);
        addFrustum(m, 2.4f, 1.2f, 0.f, 13.f, 8, crown);
    } else { // small tree
        addFrustum(m, 0.15f, 0.f, 0.1f, 3.2f, 6, trunk);
        addCap(m, 0.6f, 2.6f, 6, -1.f, crown);
        addFrustum(m, 0.6f, 2.6f, 2.0f, 5.0f, 6, crown);
        addFrustum(m, 2.0f, 5.0f, 0.f, 8.2f, 6, crown);
    }
    return m;
}

// Meshes merged per chunk, vertices relative to the chunk origin.
class ChunkedMeshes {
public:
    MeshData& at(double x, double z) {
        return m_chunks[{static_cast<i64>(std::floor(x / kChunkSize)), static_cast<i64>(std::floor(z / kChunkSize))}];
    }
    static glm::dvec3 origin(double x, double z) {
        return {std::floor(x / kChunkSize) * kChunkSize, 0.0, std::floor(z / kChunkSize) * kChunkSize};
    }
    static glm::vec3 local(double x, double y, double z) {
        const glm::dvec3 o = origin(x, z);
        return {static_cast<float>(x - o.x), static_cast<float>(y), static_cast<float>(z - o.z)};
    }
    template <class Fn>
    void forEach(Fn&& fn) {
        for (auto& [key, mesh] : m_chunks) {
            fn(glm::dvec3(static_cast<double>(key.first) * kChunkSize, 0.0, static_cast<double>(key.second) * kChunkSize), mesh);
        }
    }

private:
    std::map<std::pair<i64, i64>, MeshData> m_chunks;
};

thread_local bool g_levelBuilding = false;
thread_local double g_levelBase = 0.0;

// Buildings stand level: one base height for the whole footprint (the mean of its corners), walls reach down to the lowest corner.
struct BuildingLevel {
    double base = 0.0, lowest = 0.0;
    explicit BuildingLevel(const std::vector<Point2>& pts) {
        double sum = 0.0;
        lowest = 1e18;
        for (const Point2& p : pts) {
            const double t = terrainY(p.x, p.z);
            sum += t;
            lowest = std::min(lowest, t);
        }
        base = pts.empty() ? 0.0 : sum / static_cast<double>(pts.size());
        g_levelBuilding = true;
        g_levelBase = base;
    }
    ~BuildingLevel() { g_levelBuilding = false; }
    BuildingLevel(const BuildingLevel&) = delete;
    BuildingLevel& operator=(const BuildingLevel&) = delete;
    [[nodiscard]] double bottom() const { return std::min(kGroundY - 0.1, lowest - base - 0.25); }
};

glm::vec3 relative(const Point2& p, double y, const glm::dvec3& origin) {
    const double ground = g_levelBuilding ? g_levelBase : terrainY(p.x, p.z);
    return {static_cast<float>(p.x - origin.x), static_cast<float>(y + ground - origin.y), static_cast<float>(p.z - origin.z)};
}

// Sutherland-Hodgman against one axis-aligned half plane: keep coord(axis) * sign >= limit * sign.
void clipAxis(std::vector<Point2>& poly, std::vector<Point2>& scratch, bool xAxis, double limit, double sign) {
    scratch.clear();
    auto value = [&](const Point2& p) { return ((xAxis ? p.x : p.z) - limit) * sign; };
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Point2& a = poly[i];
        const Point2& b = poly[(i + 1) % poly.size()];
        const double va = value(a);
        const double vb = value(b);
        if (va >= 0.0) scratch.push_back(a);
        if ((va >= 0.0) != (vb >= 0.0)) {
            const double t = va / (va - vb);
            scratch.push_back({a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t});
        }
    }
    poly.swap(scratch);
}

struct CellLimit {
    i64 x0 = std::numeric_limits<i64>::min(), x1 = std::numeric_limits<i64>::max();
    i64 z0 = std::numeric_limits<i64>::min(), z1 = std::numeric_limits<i64>::max();
};

// skipTerrain: leave out what lies over the terrain grid (addTerrainGround draws the grass there).
void addGroundTriangle(ChunkedMeshes& chunks, const Point2& a, const Point2& b, const Point2& c, double y = kGroundY, const CellLimit& limit = {},
                       bool skipTerrain = false) {
    const auto x0 = std::max(limit.x0, static_cast<i64>(std::floor(std::min({a.x, b.x, c.x}) / kUvCell)));
    const auto x1 = std::min(limit.x1, static_cast<i64>(std::floor(std::max({a.x, b.x, c.x}) / kUvCell)));
    const auto z0 = std::max(limit.z0, static_cast<i64>(std::floor(std::min({a.z, b.z, c.z}) / kUvCell)));
    const auto z1 = std::min(limit.z1, static_cast<i64>(std::floor(std::max({a.z, b.z, c.z}) / kUvCell)));
    std::vector<Point2> poly;
    std::vector<Point2> scratch;
    const glm::vec3 up(0.f, 1.f, 0.f);
    for (i64 ix = x0; ix <= x1; ++ix) {
        for (i64 iz = z0; iz <= z1; ++iz) {
            const double cx = static_cast<double>(ix) * kUvCell;
            const double cz = static_cast<double>(iz) * kUvCell;
            poly.assign({a, b, c});
            clipAxis(poly, scratch, true, cx, 1.0);
            clipAxis(poly, scratch, true, cx + kUvCell, -1.0);
            clipAxis(poly, scratch, false, cz, 1.0);
            clipAxis(poly, scratch, false, cz + kUvCell, -1.0);
            if (poly.size() < 3) continue;
            const double mx = cx + kUvCell * 0.5;
            const double mz = cz + kUvCell * 0.5;
            MeshData& mesh = chunks.at(mx, mz);
            const glm::dvec3 origin = ChunkedMeshes::origin(mx, mz);
            auto uv = [&](const Point2& p) {
                return glm::vec2(static_cast<float>((p.x - cx) * kUvPerMeter), static_cast<float>((p.z - cz) * kUvPerMeter));
            };
            auto emitPoly = [&](std::vector<Point2> pl) {
                std::size_t first = 0;
                for (std::size_t k = 1; k < pl.size(); ++k) {
                    if (pl[k].x < pl[first].x - 1e-9 || (std::abs(pl[k].x - pl[first].x) <= 1e-9 && pl[k].z < pl[first].z)) first = k;
                }
                std::rotate(pl.begin(), pl.begin() + static_cast<std::ptrdiff_t>(first), pl.end());
                for (std::size_t i = 1; i + 1 < pl.size(); ++i) {
                    const glm::vec3 pa = relative(pl[0], y, origin), pb = relative(pl[i], y, origin), pc = relative(pl[i + 1], y, origin);
                    const double mx3 = (pl[0].x + pl[i].x + pl[i + 1].x) / 3.0, mz3 = (pl[0].z + pl[i].z + pl[i + 1].z) / 3.0;
                    const glm::vec3 n = glm::normalize(glm::vec3(static_cast<float>(terrainY(mx3 - 2.0, mz3) - terrainY(mx3 + 2.0, mz3)), 4.f,
                                                                  static_cast<float>(terrainY(mx3, mz3 - 2.0) - terrainY(mx3, mz3 + 2.0))));
                    addTriangle(mesh, pa, pb, pc, n, uv(pl[0]), uv(pl[i]), uv(pl[i + 1]));
                }
            };
            const te::world::Terrain* terr = terrainOrNull();
            double lox = 1e18, hix = -1e18, loz = 1e18, hiz = -1e18;
            for (const Point2& p : poly) {
                lox = std::min(lox, p.x);
                hix = std::max(hix, p.x);
                loz = std::min(loz, p.z);
                hiz = std::max(hiz, p.z);
            }
            if (!terr || hix < terr->x0 || lox > terr->x0 + terr->nx * terr->cell || hiz < terr->z0 || loz > terr->z0 + terr->nz * terr->cell) {
                emitPoly(poly);
            } else {
                const double step = terr->cell;
                std::vector<Point2> sub, scr;
                for (auto gx = static_cast<i64>(std::floor(lox / step)); gx <= static_cast<i64>(std::floor(hix / step)); ++gx) {
                    for (auto gz = static_cast<i64>(std::floor(loz / step)); gz <= static_cast<i64>(std::floor(hiz / step)); ++gz) {
                        sub = poly;
                        clipAxis(sub, scr, true, static_cast<double>(gx) * step, 1.0);
                        clipAxis(sub, scr, true, static_cast<double>(gx + 1) * step, -1.0);
                        clipAxis(sub, scr, false, static_cast<double>(gz) * step, 1.0);
                        clipAxis(sub, scr, false, static_cast<double>(gz + 1) * step, -1.0);
                        if (skipTerrain && static_cast<double>(gx) * step >= terr->x0 - 1e-6 && static_cast<double>(gx + 1) * step <= terr->x0 + (terr->nx - 1) * step + 1e-6 &&
                            static_cast<double>(gz) * step >= terr->z0 - 1e-6 && static_cast<double>(gz + 1) * step <= terr->z0 + (terr->nz - 1) * step + 1e-6)
                            continue;
                        if (sub.size() >= 3) emitPoly(sub);
                    }
                }
            }
        }
    }
}

// Grass over the whole terrain grid: one regular mesh (two triangles per cell, fixed diagonal as in Terrain::at), so it has no cracks.
void addTerrainGround(ChunkedMeshes& chunks, const te::world::Terrain& t, double y, const CellLimit& limit = {}) {
    for (int k = 0; k + 1 < t.nz; ++k) {
        for (int i = 0; i + 1 < t.nx; ++i) {
            const double x0 = t.x0 + i * t.cell, z0 = t.z0 + k * t.cell, x1 = x0 + t.cell, z1 = z0 + t.cell;
            const auto ix = static_cast<i64>(std::floor((x0 + t.cell * 0.5) / kUvCell)), iz = static_cast<i64>(std::floor((z0 + t.cell * 0.5) / kUvCell));
            if (ix < limit.x0 || ix > limit.x1 || iz < limit.z0 || iz > limit.z1) continue;
            const double cx = static_cast<double>(ix) * kUvCell, cz = static_cast<double>(iz) * kUvCell;
            MeshData& mesh = chunks.at(cx + kUvCell * 0.5, cz + kUvCell * 0.5);
            const glm::dvec3 origin = ChunkedMeshes::origin(cx + kUvCell * 0.5, cz + kUvCell * 0.5);
            const auto uv = [&](const Point2& p) { return glm::vec2(static_cast<float>((p.x - cx) * kUvPerMeter), static_cast<float>((p.z - cz) * kUvPerMeter)); };
            const Point2 p00{x0, z0}, p10{x1, z0}, p11{x1, z1}, p01{x0, z1};
            const glm::vec3 a = relative(p00, y, origin), b = relative(p10, y, origin), c = relative(p11, y, origin), e = relative(p01, y, origin);
            const auto face = [](const glm::vec3& u, const glm::vec3& v, const glm::vec3& w) {
                glm::vec3 n = glm::cross(v - u, w - u);
                n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.f, 1.f, 0.f);
                return n.y < 0.f ? -n : n;
            };
            addTriangle(mesh, a, b, c, face(a, b, c), uv(p00), uv(p10), uv(p11));
            addTriangle(mesh, a, c, e, face(a, c, e), uv(p00), uv(p11), uv(p01));
        }
    }
}

// Grass around the station when there is terrain: a regular grid of 64 m cells (heights at the corners), so it has no cracks;
// cells wholly under the terrain grid are left out.
void addSurroundGrid(ChunkedMeshes& chunks, double x0, double z0, double x1, double z1, double y, const CellLimit& limit = {}) {
    const te::world::Terrain* t = terrainOrNull();
    for (double z = z0; z < z1 - 1e-6; z += kUvCell) {
        for (double x = x0; x < x1 - 1e-6; x += kUvCell) {
            const auto ix = static_cast<i64>(std::floor((x + kUvCell * 0.5) / kUvCell)), iz = static_cast<i64>(std::floor((z + kUvCell * 0.5) / kUvCell));
            if (ix < limit.x0 || ix > limit.x1 || iz < limit.z0 || iz > limit.z1) continue;
            if (t && x >= t->x0 && x + kUvCell <= t->x0 + (t->nx - 1) * t->cell && z >= t->z0 && z + kUvCell <= t->z0 + (t->nz - 1) * t->cell) continue;
            const double cx = static_cast<double>(ix) * kUvCell, cz = static_cast<double>(iz) * kUvCell;
            MeshData& mesh = chunks.at(cx + kUvCell * 0.5, cz + kUvCell * 0.5);
            const glm::dvec3 origin = ChunkedMeshes::origin(cx + kUvCell * 0.5, cz + kUvCell * 0.5);
            const auto uv = [&](const Point2& p) { return glm::vec2(static_cast<float>((p.x - cx) * kUvPerMeter), static_cast<float>((p.z - cz) * kUvPerMeter)); };
            const Point2 p00{x, z}, p10{x + kUvCell, z}, p11{x + kUvCell, z + kUvCell}, p01{x, z + kUvCell};
            const glm::vec3 a = relative(p00, y, origin), b = relative(p10, y, origin), c = relative(p11, y, origin), e = relative(p01, y, origin);
            const auto face = [](const glm::vec3& u, const glm::vec3& v, const glm::vec3& w) {
                glm::vec3 n = glm::cross(v - u, w - u);
                n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.f, 1.f, 0.f);
                return n.y < 0.f ? -n : n;
            };
            addTriangle(mesh, a, b, c, face(a, b, c), uv(p00), uv(p10), uv(p11));
            addTriangle(mesh, a, c, e, face(a, c, e), uv(p00), uv(p11), uv(p01));
        }
    }
}

// roads.dds, four 64-row bands with the lanes along u: two-lane road, four-lane road, plain asphalt,
// paving of footpaths.
constexpr double kFourLaneWidth = 8.0; // OSM primary and wider
constexpr double kTwoLaneWidth = 5.0;  // residential and wider
constexpr double kPathWidth = 2.5;     // footway, path, cycleway: paving; between: plain asphalt
constexpr double kRoadLayer = 0.008;   // height step between road classes [m]
constexpr double kRoadJitter = 0.002;  // and between roads of one class

// Level crossings: where a road crosses tracks, one asphalt deck along the road 2 cm under the lowest rail head, over all
// tracks crossed close together, 1.6 m past the outer rails, with ramps down to the road 1.5 m further out.
constexpr double kCrossingHalfWidth = 1.6;
constexpr double kCrossingRamp = 1.5;
void addLevelCrossings(ChunkedMeshes& chunks, std::span<const te::world::Road> roads, const te::rail::TrackNetwork& track) {
    struct Segment {
        std::vector<glm::dvec3> pts;
        glm::dvec2 lo, hi;
    };
    std::vector<Segment> segs;
    for (const te::rail::TrackSegment& seg : track.segments()) {
        const double len = seg.curve.length();
        const int n = std::max(1, static_cast<int>(std::ceil(len / 2.0)));
        Segment& out = segs.emplace_back();
        out.lo = glm::dvec2(1e18);
        out.hi = glm::dvec2(-1e18);
        for (int i = 0; i <= n; ++i) {
            out.pts.push_back(seg.curve.position(len * i / n));
            out.lo = glm::min(out.lo, glm::dvec2(out.pts.back().x, out.pts.back().z));
            out.hi = glm::max(out.hi, glm::dvec2(out.pts.back().x, out.pts.back().z));
        }
    }
    if (segs.empty()) return;
    auto cross2 = [](glm::dvec2 u, glm::dvec2 v) { return u.x * v.y - u.y * v.x; };
    struct Hit {
        double along, y, reach;
    };
    std::vector<Hit> hits;
    for (const te::world::Road& road : roads) {
        for (std::size_t k = 0; k + 1 < road.points.size(); ++k) {
            const glm::dvec2 ra(road.points[k].x, road.points[k].z), rb(road.points[k + 1].x, road.points[k + 1].z);
            const glm::dvec2 rd = rb - ra;
            const double rlen = glm::length(rd);
            if (rlen < 1e-6) continue;
            const glm::dvec2 rdir = rd / rlen, rn(-rdir.y, rdir.x);
            const double m = road.width;
            hits.clear();
            for (const Segment& sg : segs) {
                if (std::max(ra.x, rb.x) < sg.lo.x - m || std::min(ra.x, rb.x) > sg.hi.x + m || std::max(ra.y, rb.y) < sg.lo.y - m ||
                    std::min(ra.y, rb.y) > sg.hi.y + m)
                    continue;
                for (std::size_t i = 0; i + 1 < sg.pts.size(); ++i) {
                    const glm::dvec2 p(sg.pts[i].x, sg.pts[i].z), q(sg.pts[i + 1].x, sg.pts[i + 1].z), td = q - p;
                    const double den = cross2(td, rd);
                    if (std::abs(den) < 1e-9) continue;
                    const double t = cross2(ra - p, rd) / den, u = cross2(ra - p, td) / den;
                    if (t < 0.0 || t > 1.0 || u < 0.0 || u > 1.0) continue;
                    const double sinA = std::abs(cross2(glm::normalize(td), rdir));
                    const double reach = std::min(8.0, kCrossingHalfWidth / std::max(sinA, 0.2));
                    hits.push_back({u * rlen, sg.pts[i].y + (sg.pts[i + 1].y - sg.pts[i].y) * t, reach});
                }
            }
            if (hits.empty()) continue;
            std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.along < y.along; });
            std::size_t first = 0;
            while (first < hits.size()) {
                double s0 = hits[first].along - hits[first].reach, s1 = hits[first].along + hits[first].reach;
                double top = hits[first].y;
                std::size_t last = first + 1;
                while (last < hits.size() && hits[last].along - hits[last].reach <= s1 + 2.0 * kCrossingRamp) {
                    s1 = std::max(s1, hits[last].along + hits[last].reach);
                    top = std::min(top, hits[last].y);
                    ++last;
                }
                first = last;
                top -= 0.02;
                const double low = kRoadY + 0.004;
                const double half = road.width * 0.5;
                const glm::dvec2 mid = ra + rdir * ((s0 + s1) * 0.5);
                MeshData& mesh = chunks.at(mid.x, mid.y);
                const glm::dvec3 origin = ChunkedMeshes::origin(mid.x, mid.y);
                auto at = [&](double along, double side, double y, bool absolute) {
                    const glm::dvec2 w = ra + rdir * along + rn * side;
                    return std::pair{relative({w.x, w.y}, absolute ? y - terrainY(w.x, w.y) : y, origin),
                                     glm::vec2(static_cast<float>(w.x * kUvPerMeter), static_cast<float>(w.y * kUvPerMeter))};
                };
                auto quad = [&](double a0, double y0, bool abs0, double a1, double y1, bool abs1) {
                    const auto [p00, u00] = at(a0, -half, y0, abs0);
                    const auto [p10, u10] = at(a0, half, y0, abs0);
                    const auto [p11, u11] = at(a1, half, y1, abs1);
                    const auto [p01, u01] = at(a1, -half, y1, abs1);
                    const glm::vec3 nrm = glm::normalize(glm::cross(p11 - p00, p10 - p00));
                    const glm::vec3 up = nrm.y < 0.f ? -nrm : nrm;
                    addTriangle(mesh, p00, p10, p11, up, u00, u10, u11);
                    addTriangle(mesh, p00, p11, p01, up, u00, u11, u01);
                };
                quad(s0, top, true, s1, top, true);
                quad(s0 - kCrossingRamp, low, false, s0, top, true);
                quad(s1, top, true, s1 + kCrossingRamp, low, false);
            }
        }
    }
}

void addRoad(ChunkedMeshes& chunks, const te::world::Road& road, std::size_t index) {
    std::vector<glm::dvec2> pts;
    for (const Point2& p : road.points) {
        if (pts.empty() || glm::length(glm::dvec2(p.x, p.z) - pts.back()) > 1e-3) pts.emplace_back(p.x, p.z);
    }
    if (pts.size() < 2) return;
    MeshData& mesh = chunks.at(pts[0].x, pts[0].y);
    const glm::dvec3 origin = ChunkedMeshes::origin(pts[0].x, pts[0].y);
    const double half = road.width * 0.5;
    auto normalOf = [&](std::size_t i) {
        const glm::dvec2 d = glm::normalize(pts[i + 1] - pts[i]);
        return glm::dvec2(-d.y, d.x);
    };
    std::vector<glm::dvec2> offsets(pts.size());
    for (std::size_t i = 0; i < pts.size(); ++i) {
        if (i == 0 || i + 1 == pts.size()) {
            offsets[i] = normalOf(i == 0 ? 0 : i - 1) * half;
            continue;
        }
        const glm::dvec2 n0 = normalOf(i - 1);
        const glm::dvec2 n1 = normalOf(i);
        const glm::dvec2 sum = n0 + n1;
        const glm::dvec2 miter = glm::length(sum) > 1e-6 ? glm::normalize(sum) : n1;
        offsets[i] = miter * (half / std::max(glm::dot(miter, n1), 0.35));
    }
    const glm::vec3 up(0.f, 1.f, 0.f);
    const float inset = 0.5f / 128.f;
    const int band = road.width >= kFourLaneWidth ? 1 : road.width >= kTwoLaneWidth ? 0 : road.width > kPathWidth ? 2 : 3;
    const int layer = band == 1 ? 3 : band == 0 ? 2 : band == 2 ? 1 : 0;
    const float vLeft = static_cast<float>(band) * 0.25f + inset;
    const float vRight = static_cast<float>(band + 1) * 0.25f - inset;
    const double metersPerU = band == 1 ? road.width : 2.0 * road.width;
    const double y = kRoadY + layer * kRoadLayer + static_cast<double>(index % 3) * kRoadJitter;
    auto at = [&](const glm::dvec2& p) { return relative({p.x, p.y}, y, origin); };
    auto at2 = [&](const glm::dvec2& p, double yy) { return relative({p.x, p.y}, yy, origin); };
    double along = 0.0;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::vec3 l0 = at(pts[i] + offsets[i]);
        const glm::vec3 r0 = at(pts[i] - offsets[i]);
        const glm::vec3 l1 = at(pts[i + 1] + offsets[i + 1]);
        const glm::vec3 r1 = at(pts[i + 1] - offsets[i + 1]);
        const auto u0 = static_cast<float>(along / metersPerU);
        along += glm::length(pts[i + 1] - pts[i]);
        const auto u1 = static_cast<float>(along / metersPerU);
        addTriangle(mesh, l0, r0, r1, up, {u0, vLeft}, {u0, vRight}, {u1, vRight});
        addTriangle(mesh, l0, r1, l1, up, {u0, vLeft}, {u1, vRight}, {u1, vLeft});
    }
    if (road.width < kTwoLaneWidth) return;
    const double curbY = y + 0.1;
    const double walk = 1.5;
    const float pv0 = 3.f * 0.25f + inset, pv1 = 4.f * 0.25f - inset;
    for (const double side : {1.0, -1.0}) {
        double run = 0.0;
        for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
            const glm::dvec2 e0 = glm::length(offsets[i]) > 1e-9 ? glm::normalize(offsets[i]) : glm::dvec2(0.0);
            const glm::dvec2 e1 = glm::length(offsets[i + 1]) > 1e-9 ? glm::normalize(offsets[i + 1]) : glm::dvec2(0.0);
            const glm::dvec2 in0 = pts[i] + e0 * (glm::length(offsets[i]) * side);
            const glm::dvec2 out0 = pts[i] + e0 * ((glm::length(offsets[i]) + walk) * side);
            const glm::dvec2 in1 = pts[i + 1] + e1 * (glm::length(offsets[i + 1]) * side);
            const glm::dvec2 out1 = pts[i + 1] + e1 * ((glm::length(offsets[i + 1]) + walk) * side);
            const double len = glm::length(pts[i + 1] - pts[i]);
            const auto u0 = static_cast<float>(run / 3.0);
            const auto u1 = static_cast<float>((run + len) / 3.0);
            run += len;
            const glm::vec3 a0 = at2(in0, curbY), b0 = at2(out0, curbY), a1 = at2(in1, curbY), b1 = at2(out1, curbY);
            if (side > 0.0) {
                addTriangle(mesh, b0, a0, a1, up, {u0, pv1}, {u0, pv0}, {u1, pv0});
                addTriangle(mesh, b0, a1, b1, up, {u0, pv1}, {u1, pv0}, {u1, pv1});
            } else {
                addTriangle(mesh, a0, b0, b1, up, {u0, pv0}, {u0, pv1}, {u1, pv1});
                addTriangle(mesh, a0, b1, a1, up, {u0, pv0}, {u1, pv1}, {u1, pv0});
            }
        }
    }
}

// Facade atlas (assets/pack/<pack>/tiling_texture/facades.dds): one 3 m bay wide, kFacadeStyles styles stacked;
// each style is an upper floor band over a ground floor band. Style and floor count come from the
// footprint, so a building looks the same on every load.
constexpr int kFacadeStyles = 8;
constexpr double kBayWidth = 3.0;
constexpr double kFloorHeight = 3.2;
constexpr float kFacadeTexels = 512.f;
constexpr double kRoofUvPerMeter = 0.2;

// Keep the part of `poly` with dot(p, n) * sign >= limit * sign (Sutherland-Hodgman, one line).
void clipLine(std::vector<Point2>& poly, glm::dvec2 n, double limit, double sign) {
    std::vector<Point2> out;
    auto value = [&](const Point2& p) { return (p.x * n.x + p.z * n.y - limit) * sign; };
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Point2& a = poly[i];
        const Point2& b = poly[(i + 1) % poly.size()];
        const double va = value(a);
        const double vb = value(b);
        if (va >= 0.0) out.push_back(a);
        if ((va >= 0.0) != (vb >= 0.0)) {
            const double t = va / (va - vb);
            out.push_back({a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t});
        }
    }
    poly.swap(out);
}

// Gable roof over a (near-rectangular) footprint: ridge along the longer side of the smallest edge-aligned
// bounding rectangle, slopes down to the walls; gable ends close the walls up to the roof.
void addGableRoof(MeshData& wallMesh, MeshData& roofMesh, const std::vector<Point2>& pts, const te::world::Building& b,
                  const glm::dvec3& origin, glm::vec2 gableUv, double roofUvPerMeter = kRoofUvPerMeter) {
    glm::dvec2 across(0.0);
    double lo = 0.0, hi = 0.0, bestArea = 1e300;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Point2& p = pts[i];
        const Point2& q = pts[(i + 1) % pts.size()];
        glm::dvec2 u(q.x - p.x, q.z - p.z);
        if (glm::length(u) < 1e-4) continue;
        u = glm::normalize(u);
        const glm::dvec2 v(-u.y, u.x);
        double u0 = 1e300, u1 = -1e300, v0 = 1e300, v1 = -1e300;
        for (const Point2& k : pts) {
            const double su = k.x * u.x + k.z * u.y;
            const double sv = k.x * v.x + k.z * v.y;
            u0 = std::min(u0, su);
            u1 = std::max(u1, su);
            v0 = std::min(v0, sv);
            v1 = std::max(v1, sv);
        }
        if ((u1 - u0) * (v1 - v0) >= bestArea) continue;
        bestArea = (u1 - u0) * (v1 - v0);
        const bool alongU = u1 - u0 >= v1 - v0; // ridge along the longer side
        across = alongU ? v : u;
        lo = alongU ? v0 : u0;
        hi = alongU ? v1 : u1;
    }
    const double mid = 0.5 * (lo + hi);
    const double half = std::max(0.5 * (hi - lo), 0.1);
    auto heightAt = [&](const Point2& p) {
        const double s = p.x * across.x + p.z * across.y;
        return b.height + b.roof * std::max(0.0, 1.0 - std::abs(s - mid) / half);
    };
    auto roofUv = [&](const glm::vec3& p) {
        return glm::vec2(static_cast<float>(p.x * roofUvPerMeter), static_cast<float>(p.z * roofUvPerMeter));
    };
    for (const double sign : {1.0, -1.0}) {
        std::vector<Point2> side = pts;
        clipLine(side, across, mid, sign);
        if (side.size() < 3) continue;
        const std::vector<u32> tris = te::world::triangulatePolygon(side);
        for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
            const glm::vec3 p0 = relative(side[tris[i]], heightAt(side[tris[i]]), origin);
            const glm::vec3 p1 = relative(side[tris[i + 1]], heightAt(side[tris[i + 1]]), origin);
            const glm::vec3 p2 = relative(side[tris[i + 2]], heightAt(side[tris[i + 2]]), origin);
            glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
            if (glm::length(n) < 1e-6f) continue;
            n = glm::normalize(n);
            if (n.y < 0.f) n = -n;
            addTriangle(roofMesh, p0, p1, p2, n, roofUv(p0), roofUv(p1), roofUv(p2));
        }
    }
    // Gables: wall pieces between the eaves (b.height) and the roof, split where an edge crosses the ridge.
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Point2& a = pts[i];
        const Point2& c = pts[(i + 1) % pts.size()];
        const glm::dvec2 e(c.x - a.x, c.z - a.z);
        if (glm::length(e) < 1e-4) continue;
        const glm::dvec2 out = glm::normalize(glm::dvec2(e.y, -e.x));
        const glm::vec3 n(static_cast<float>(out.x), 0.f, static_cast<float>(out.y));
        std::array<Point2, 3> run{a, c, c};
        std::size_t count = 2;
        const double sa = a.x * across.x + a.z * across.y - mid;
        const double sc = c.x * across.x + c.z * across.y - mid;
        if ((sa > 0.0) != (sc > 0.0) && std::abs(sa - sc) > 1e-9) {
            const double t = sa / (sa - sc);
            run = {a, Point2{a.x + (c.x - a.x) * t, a.z + (c.z - a.z) * t}, c};
            count = 3;
        }
        for (std::size_t k = 0; k + 1 < count; ++k) {
            const double ha = heightAt(run[k]) - b.height;
            const double hc = heightAt(run[k + 1]) - b.height;
            if (ha < 0.05 && hc < 0.05) continue;
            const glm::vec3 a0 = relative(run[k], b.height, origin);
            const glm::vec3 c0 = relative(run[k + 1], b.height, origin);
            const glm::vec3 a1 = relative(run[k], b.height + ha, origin);
            const glm::vec3 c1 = relative(run[k + 1], b.height + hc, origin);
            addTriangle(wallMesh, a0, c0, c1, n, gableUv, gableUv, gableUv);
            if (ha >= 0.05) addTriangle(wallMesh, a0, c1, a1, n, gableUv, gableUv, gableUv);
        }
    }
}

void addLegacyBuilding(ChunkedMeshes& walls, ChunkedMeshes& roofs, const te::world::Building& b) {
    if (b.points.size() < 3) return;
    std::vector<Point2> pts = b.points;
    if (te::world::polygonArea(pts) < 0.0) std::reverse(pts.begin(), pts.end());
    MeshData& wallMesh = walls.at(pts[0].x, pts[0].z);
    MeshData& roofMesh = roofs.at(pts[0].x, pts[0].z);
    const glm::dvec3 origin = ChunkedMeshes::origin(pts[0].x, pts[0].z);
    const int style = static_cast<int>(hashPoint(pts[0].x, pts[0].z) % static_cast<u32>(kFacadeStyles));
    const float styleV = static_cast<float>(style) / static_cast<float>(kFacadeStyles);
    const float bandV = 0.5f / static_cast<float>(kFacadeStyles);
    const float inset = 0.5f / kFacadeTexels;
    const int floors = std::max(1, static_cast<int>(std::lround(b.height / kFloorHeight)));
    const double floorHeight = b.height / floors;
    const BuildingLevel level(pts);
    const double bottom = level.bottom();
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Point2& a = pts[i];
        const Point2& c = pts[(i + 1) % pts.size()];
        const glm::dvec2 e(c.x - a.x, c.z - a.z);
        const double len = glm::length(e);
        if (len < 1e-4) continue;
        const glm::dvec2 out = glm::normalize(glm::dvec2(e.y, -e.x));
        const glm::vec3 n(static_cast<float>(out.x), 0.f, static_cast<float>(out.y));
        const auto bays = static_cast<float>(std::max(1L, std::lround(len / kBayWidth)));
        for (int f = 0; f < floors; ++f) {
            const double y0 = f == 0 ? bottom : floorHeight * f;
            const double y1 = floorHeight * (f + 1);
            const float top = styleV + (f == 0 ? bandV : 0.f) + inset;
            const float base = top + bandV - 2.f * inset;
            const glm::vec3 a0 = relative(a, y0, origin);
            const glm::vec3 a1 = relative(a, y1, origin);
            const glm::vec3 c0 = relative(c, y0, origin);
            const glm::vec3 c1 = relative(c, y1, origin);
            addTriangle(wallMesh, a0, c0, c1, n, {0.f, base}, {bays, base}, {bays, top});
            addTriangle(wallMesh, a0, c1, a1, n, {0.f, base}, {bays, top}, {0.f, top});
        }
    }
    if (b.roof > 0.0) {
        addGableRoof(wallMesh, roofMesh, pts, b, origin, {0.02f, styleV + bandV + 3.f * inset});
        return;
    }
    const std::vector<u32> tris = te::world::triangulatePolygon(pts);
    const glm::vec3 up(0.f, 1.f, 0.f);
    auto roofCorner = [&](u32 k) { return relative(pts[k], b.height, origin); };
    auto roofUv = [&](const glm::vec3& p) {
        return glm::vec2(static_cast<float>(p.x * kRoofUvPerMeter), static_cast<float>(p.z * kRoofUvPerMeter));
    };
    for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
        const glm::vec3 p0 = roofCorner(tris[i]);
        const glm::vec3 p1 = roofCorner(tris[i + 1]);
        const glm::vec3 p2 = roofCorner(tris[i + 2]);
        addTriangle(roofMesh, p0, p1, p2, up, roofUv(p0), roofUv(p1), roofUv(p2));
    }
}

// Building classes (pack tiling_texture/facades.txt: "class file cols rows cellW cellH") and roof kinds (roofs.txt: "kind file").
// Filled in createShared before any mesh is built; read-only afterwards (background chunk builders read it).
struct FacadeClass {
    int cols = 4, rows = 3;
    double cellW = 4.0, cellH = 3.0;
};
struct BuildingTables {
    std::unordered_map<std::string, int> classIndex;
    std::vector<FacadeClass> classes;
    std::unordered_map<std::string, int> roofIndex;
};
BuildingTables g_tables;

struct BuildingSinks {
    ChunkedMeshes walls, roofs;
    std::vector<ChunkedMeshes> classWalls, roofKinds;
    BuildingSinks() : classWalls(g_tables.classes.size() * (te::kBuildingTints.size() + 1)), roofKinds(g_tables.roofIndex.size()) {}
};

constexpr double kClassRoofUvPerMeter = 0.25;

void addClassBuilding(BuildingSinks& s, const te::world::Building& b, int cls, int tint, const std::string& roofOverride) {
    if (b.points.size() < 3) return;
    std::vector<Point2> pts = b.points;
    if (te::world::polygonArea(pts) < 0.0) std::reverse(pts.begin(), pts.end());
    const FacadeClass& fc = g_tables.classes[static_cast<std::size_t>(cls)];
    MeshData& wallMesh = s.classWalls[static_cast<std::size_t>(cls) * (te::kBuildingTints.size() + 1) + static_cast<std::size_t>(tint)].at(pts[0].x, pts[0].z);
    const u32 h0 = hashPoint(pts[0].x, pts[0].z);
    static constexpr std::array<const char*, 3> kGableRoofs{"tiles_red", "tiles_brown", "slate"};
    static constexpr std::array<const char*, 3> kFlatRoofs{"flat_tar", "flat_gravel", "metal_grey"};
    std::string roofName = b.roof > 0.0 ? kGableRoofs[(h0 >> 4) % 3] : kFlatRoofs[(h0 >> 4) % 3];
    if (!roofOverride.empty() && g_tables.roofIndex.contains(roofOverride)) roofName = roofOverride;
    const auto ri = g_tables.roofIndex.find(roofName);
    MeshData& roofMesh = (ri != g_tables.roofIndex.end() ? s.roofKinds[static_cast<std::size_t>(ri->second)] : s.roofs).at(pts[0].x, pts[0].z);
    const glm::dvec3 origin = ChunkedMeshes::origin(pts[0].x, pts[0].z);
    const float inset = 0.002f;
    const auto cols = static_cast<float>(fc.cols), rows = static_cast<float>(fc.rows);
    const int floors = std::max(1, static_cast<int>(std::lround(b.height / fc.cellH)));
    const double floorHeight = b.height / floors;
    const BuildingLevel level(pts);
    const double bottom = level.bottom();
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Point2& a = pts[i];
        const Point2& c = pts[(i + 1) % pts.size()];
        const glm::dvec2 e(c.x - a.x, c.z - a.z);
        const double len = glm::length(e);
        if (len < 1e-4) continue;
        const glm::dvec2 out = glm::normalize(glm::dvec2(e.y, -e.x));
        const glm::vec3 n(static_cast<float>(out.x), 0.f, static_cast<float>(out.y));
        const int bays = static_cast<int>(std::max(1L, std::lround(len / fc.cellW)));
        const bool narrow = len / bays < 1.5;
        for (int k = 0; k < bays; ++k) {
            const double t0 = static_cast<double>(k) / bays, t1 = static_cast<double>(k + 1) / bays;
            const Point2 pa{a.x + (c.x - a.x) * t0, a.z + (c.z - a.z) * t0};
            const Point2 pc{a.x + (c.x - a.x) * t1, a.z + (c.z - a.z) * t1};
            const u32 hh = hashPoint(a.x + k * 7.13, a.z + static_cast<double>(i) * 5.71);
            for (int f = 0; f < floors; ++f) {
                const double y0 = f == 0 ? bottom : floorHeight * f;
                const double y1 = floorHeight * (f + 1);
                int row = f == 0 ? 0 : 1;
                int col = f == 0 ? static_cast<int>((hh >> 3) % 3) : static_cast<int>((hh >> (9 + f % 8)) % 4);
                if (narrow) {
                    col = fc.cols - 1;
                    row = fc.rows - 1;
                }
                const float u0 = static_cast<float>(col) / cols + inset, u1 = static_cast<float>(col + 1) / cols - inset;
                const float vTop = static_cast<float>(row) / rows + inset, vBase = static_cast<float>(row + 1) / rows - inset;
                const glm::vec3 a0 = relative(pa, y0, origin);
                const glm::vec3 a1 = relative(pa, y1, origin);
                const glm::vec3 c0 = relative(pc, y0, origin);
                const glm::vec3 c1 = relative(pc, y1, origin);
                addTriangle(wallMesh, a0, c0, c1, n, {u0, vBase}, {u1, vBase}, {u1, vTop});
                addTriangle(wallMesh, a0, c1, a1, n, {u0, vBase}, {u1, vTop}, {u0, vTop});
            }
        }
    }
    const glm::vec2 blank((static_cast<float>(fc.cols) - 0.5f) / cols, 1.5f / rows);
    if (b.roof > 0.0) {
        addGableRoof(wallMesh, roofMesh, pts, b, origin, blank, kClassRoofUvPerMeter);
        return;
    }
    const std::vector<u32> tris = te::world::triangulatePolygon(pts);
    const glm::vec3 up(0.f, 1.f, 0.f);
    auto roofCorner = [&](u32 k) { return relative(pts[k], b.height, origin); };
    auto roofUv = [&](const glm::vec3& p) {
        return glm::vec2(static_cast<float>(p.x * kClassRoofUvPerMeter), static_cast<float>(p.z * kClassRoofUvPerMeter));
    };
    for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
        const glm::vec3 p0 = roofCorner(tris[i]);
        const glm::vec3 p1 = roofCorner(tris[i + 1]);
        const glm::vec3 p2 = roofCorner(tris[i + 2]);
        addTriangle(roofMesh, p0, p1, p2, up, roofUv(p0), roofUv(p1), roofUv(p2));
    }
}

void addBuilding(BuildingSinks& s, const te::world::Building& b) {
    // Class text: <class>[@<wall tint hex>][^<roof kind>]
    const std::size_t at = b.cls.find('@');
    const std::size_t hat = b.cls.find('^');
    const std::string name = b.cls.substr(0, std::min(at, hat));
    const std::string roofKind = hat == std::string::npos ? std::string() : b.cls.substr(hat + 1);
    int tint = 0;
    if (at != std::string::npos) {
        const std::string_view hex = std::string_view(b.cls).substr(at + 1, (hat != std::string::npos && hat > at ? hat : b.cls.size()) - at - 1);
        for (std::size_t k = 0; k < te::kBuildingTints.size(); ++k) {
            if (te::kBuildingTints[k] == hex) tint = static_cast<int>(k) + 1;
        }
    }
    const auto ci = name.empty() ? g_tables.classIndex.end() : g_tables.classIndex.find(name);
    if (ci == g_tables.classIndex.end()) addLegacyBuilding(s.walls, s.roofs, b);
    else addClassBuilding(s, b, ci->second, tint, roofKind);
}

// Box from y0 to y1 around the segment a-c (half thickness `half`), sides and top only.
void addSlab(MeshData& m, const glm::dvec3& origin, glm::dvec2 a, glm::dvec2 c, double half, double y0, double y1, glm::vec2 uv) {
    const glm::dvec2 d = glm::normalize(c - a);
    const glm::dvec2 s(-d.y * half, d.x * half);
    const std::array<glm::dvec2, 4> q{a - d * half - s, c + d * half - s, c + d * half + s, a - d * half + s};
    for (std::size_t i = 0; i < 4; ++i) {
        const glm::dvec2 p0 = q[i];
        const glm::dvec2 p1 = q[(i + 1) % 4];
        const glm::dvec2 e = p1 - p0;
        const glm::vec3 n = glm::normalize(glm::vec3(static_cast<float>(e.y), 0.f, static_cast<float>(-e.x)));
        const glm::vec3 b0 = relative({p0.x, p0.y}, y0, origin), b1 = relative({p1.x, p1.y}, y0, origin);
        const glm::vec3 t0 = relative({p0.x, p0.y}, y1, origin), t1 = relative({p1.x, p1.y}, y1, origin);
        addTriangle(m, b0, b1, t1, n, uv, uv, uv);
        addTriangle(m, b0, t1, t0, n, uv, uv, uv);
    }
    const glm::vec3 up(0.f, 1.f, 0.f);
    addTriangle(m, relative({q[0].x, q[0].y}, y1, origin), relative({q[1].x, q[1].y}, y1, origin),
                relative({q[2].x, q[2].y}, y1, origin), up, uv, uv, uv);
    addTriangle(m, relative({q[0].x, q[0].y}, y1, origin), relative({q[2].x, q[2].y}, y1, origin),
                relative({q[3].x, q[3].y}, y1, origin), up, uv, uv, uv);
}

// Fence: posts every kFencePostSpacing metres; concrete panels (palette) or a wire mesh (two faces, alpha-tested).
void addFence(ChunkedMeshes& solid, ChunkedMeshes& wire, const te::world::Fence& f) {
    if (f.points.size() < 2) return;
    MeshData& s = solid.at(f.points[0].x, f.points[0].z);
    MeshData& w = wire.at(f.points[0].x, f.points[0].z);
    const glm::dvec3 origin = ChunkedMeshes::origin(f.points[0].x, f.points[0].z);
    const bool concrete = f.kind == 1;
    const double height = concrete ? kConcreteFenceHeight : kMeshFenceHeight;
    double along = 0.0;
    for (std::size_t i = 0; i + 1 < f.points.size(); ++i) {
        const glm::dvec2 a(f.points[i].x, f.points[i].z);
        const glm::dvec2 c(f.points[i + 1].x, f.points[i + 1].z);
        const double len = glm::length(c - a);
        if (len < 0.05) continue;
        const glm::dvec2 d = (c - a) / len;
        const int posts = std::max(1, static_cast<int>(std::ceil(len / kFencePostSpacing)));
        for (int k = 0; k <= posts; ++k) {
            if (k == 0 && i > 0) continue;
            const glm::dvec2 p = a + d * (len * k / posts);
            addSlab(s, origin, p - d * 0.06, p + d * 0.06, concrete ? 0.09 : 0.03, kGroundY, height + 0.05, paletteUv(kPost));
        }
        if (concrete) {
            addSlab(s, origin, a, c, 0.04, kGroundY, height, paletteUv(kConcrete));
        } else {
            const auto u0 = static_cast<float>(along * kFenceMeshUvPerMeter);
            const auto u1 = static_cast<float>((along + len) * kFenceMeshUvPerMeter);
            const auto v = static_cast<float>(height * kFenceMeshUvPerMeter);
            const glm::vec3 a0 = relative({a.x, a.y}, 0.0, origin), c0 = relative({c.x, c.y}, 0.0, origin);
            const glm::vec3 a1 = relative({a.x, a.y}, height, origin), c1 = relative({c.x, c.y}, height, origin);
            const glm::vec3 n(static_cast<float>(d.y), 0.f, static_cast<float>(-d.x));
            for (const float sgn : {1.f, -1.f}) {
                addTriangle(w, a0, c0, c1, n * sgn, {u0, v}, {u1, v}, {u1, 0.f});
                addTriangle(w, a0, c1, a1, n * sgn, {u0, v}, {u1, 0.f}, {u0, 0.f});
            }
        }
        along += len;
    }
}

// Fence model pieces along a polyline: whole pieces per segment, stretched along X to fit exactly.
void addFenceInstances(std::vector<te::render::Instance>& out, const te::world::Fence& f, double x0, double x1) {
    const double pitch = x1 - x0;
    for (std::size_t i = 0; i + 1 < f.points.size(); ++i) {
        const glm::dvec2 a(f.points[i].x, f.points[i].z);
        const glm::dvec2 c(f.points[i + 1].x, f.points[i + 1].z);
        const double len = glm::length(c - a);
        if (len < 0.3) continue;
        const glm::dvec2 d = (c - a) / len;
        const int n = std::max(1, static_cast<int>(std::lround(len / pitch)));
        const double step = len / n;
        const double sx = step / pitch;
        te::render::Instance inst;
        inst.rotation = glm::angleAxis(static_cast<float>(std::atan2(-d.y, d.x)), glm::vec3(0.f, 1.f, 0.f));
        inst.scale = glm::vec3(static_cast<float>(sx), 1.f, 1.f);
        for (int k = 0; k < n; ++k) {
            const glm::dvec2 p = a + d * (step * k - x0 * sx);
            inst.position = {p.x, terrainY(p.x, p.y), p.y};
            out.push_back(inst);
        }
    }
}

// Flat strip along the connector tracks: kConnectorStripWidth wide, kConnectorLength long.
bool addConnectorStrip(MeshData& mesh, glm::dvec3& origin, const te::rail::TrackNetwork& track, const te::world::Connector& c) {
    glm::dvec3 outer(0.0);
    glm::dvec3 dir(0.0);
    int used = 0;
    for (int t = 0; t < c.tracks && t < 2; ++t) {
        const te::rail::EndRef e = c.ends[static_cast<std::size_t>(t)];
        if (e.segment >= track.segments().size()) return false;
        outer += track.endPosition(e);
        dir += te::rail::outwardDirection(track.segment(e.segment), e.end);
        ++used;
    }
    if (used == 0) return false;
    outer /= static_cast<double>(used);
    dir.y = 0.0;
    if (glm::length(dir) < 1e-6) return false;
    dir = glm::normalize(dir);
    const glm::dvec3 side(-dir.z * te::world::kConnectorStripWidth * 0.5, 0.0, dir.x * te::world::kConnectorStripWidth * 0.5);
    origin = glm::dvec3(outer.x, 0.0, outer.z);
    const glm::dvec3 back = -dir * te::world::kConnectorLength;
    auto at = [&](const glm::dvec3& p) { return glm::vec3(static_cast<float>(p.x), static_cast<float>(kStripY), static_cast<float>(p.z)); };
    const glm::vec3 up(0.f, 1.f, 0.f);
    const glm::vec2 uv = paletteUv(kGravel);
    addTriangle(mesh, at(side), at(-side), at(back - side), up, uv, uv, uv);
    addTriangle(mesh, at(side), at(back - side), at(back + side), up, uv, uv, uv);
    return true;
}

} // namespace

void SceneryVisuals::createShared(te::render::Renderer& renderer, const std::filesystem::path& assetsDir) {
    m_shared = true;
    const std::filesystem::path grassPath = findAsset(assetsDir, "grass_texture", "grass.dds");
    auto grass = te::assets::loadDds(grassPath);
    if (!grass) TE_LOG_WARN("app", "{} (using plain green)", grass.error().message);
    const te::rhi::TextureHandle grassTex = renderer.createTexture(
        grass ? grass.value() : te::assets::solidColorTexture(72, 104, 44), "grass");
    m_grass = renderer.createMaterial({.albedo = grassTex, .macro = 1.f});
    m_palette = renderer.createMaterial({.albedo = renderer.createTexture(paletteTexture(), "scenery_palette")});
    m_roads = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "roads.dds", 80, 80, 78)});
    renderer.setMacroTexture(loadSceneryTexture(renderer, assetsDir, "texture", "noise.dds", 128, 128, 128));
    m_facades = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "tiling_texture", "facades.dds", 200, 190, 175)});
    m_fenceMesh = renderer.createMaterial({.albedo = renderer.createTexture(fenceMeshTexture(), "fence_mesh")});
    m_roofs = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "tiling_texture", "roofs.dds", 90, 88, 85)});
    g_tables = {};
    m_classMats.clear();
    m_roofKindMats.clear();
    for (const std::filesystem::path& dir : assetTypeDirs(assetsDir, "tiling_texture")) {
        for (const char* list : {"facades.txt", "roofs.txt"}) {
            std::ifstream in(dir / list);
            for (std::string line; std::getline(in, line);) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream ls(line);
                std::string name, file;
                if (!(ls >> name >> file)) continue;
                const auto texture = loadSceneryTexture(renderer, assetsDir, "tiling_texture", file + ".dds", 200, 190, 175);
                const te::render::MaterialHandle mat = renderer.createMaterial({.albedo = texture});
                if (std::string_view(list) == "facades.txt") {
                    FacadeClass fc;
                    ls >> fc.cols >> fc.rows >> fc.cellW >> fc.cellH;
                    if (g_tables.classIndex.contains(name) || fc.cols < 1 || fc.rows < 1 || fc.cellW <= 0.0 || fc.cellH <= 0.0) continue;
                    g_tables.classIndex[name] = static_cast<int>(g_tables.classes.size());
                    g_tables.classes.push_back(fc);
                    m_classMats.push_back(mat);
                    for (const std::string_view hex : te::kBuildingTints) {
                        const auto channel = [&](std::size_t k) {
                            const float v = static_cast<float>(std::stoi(std::string(hex.substr(k * 2, 2)), nullptr, 16)) / 255.f;
                            return std::pow(0.3f + 0.7f * v, 2.2f);
                        };
                        m_classMats.push_back(renderer.createMaterial({.albedo = texture, .baseColor = {channel(0), channel(1), channel(2), 1.f}}));
                    }
                } else {
                    if (g_tables.roofIndex.contains(name)) continue;
                    g_tables.roofIndex[name] = static_cast<int>(m_roofKindMats.size());
                    m_roofKindMats.push_back(mat);
                }
            }
        }
    }
    m_paintMaterials[0] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(168, 152, 118, 9, 9, 18, 11u), "paint_sand"), .macro = 1.f});
    m_paintMaterials[1] = m_grass;
    m_paintMaterials[2] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(128, 124, 118, 18, 3, 30, 23u), "paint_stone"), .macro = 1.f});
    m_paintMaterials[3] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(70, 70, 72, 6, 11, 10, 37u), "paint_asphalt"), .macro = 0.5f});
    m_paintMaterials[4] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(176, 150, 70, 12, 5, 22, 51u, 4, 34), "paint_farmland"), .macro = 1.f});
    m_paintMaterials[5] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(150, 148, 142, 7, 13, 14, 61u), "paint_concrete"), .macro = 0.5f});
    m_paintMaterials[6] = renderer.createMaterial({.albedo = renderer.createTexture(paintTexture(112, 92, 66, 12, 5, 22, 71u), "paint_earth"), .macro = 1.f});
    loadFenceModels(renderer, assetsDir);
    std::map<std::filesystem::path, te::render::MaterialHandle> atlases;
    struct Decoded {
        std::vector<u8> rgba;
        u32 width = 0, height = 0;
    };
    std::map<std::filesystem::path, Decoded> decoded;
    std::vector<std::pair<TreeModel, std::filesystem::path>> cpuModels;
    for (const char* type : {"tree", "bush", "grass"}) {
        for (const std::filesystem::path& dir : assetTypeDirs(assetsDir, type)) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                if (e.path().extension() != ".txt") continue;
                auto models = loadTreeModels(e.path());
                if (!models) {
                    TE_LOG_WARN("app", "{}", models.error().message);
                    continue;
                }
                auto it = atlases.find(models.value().texture);
                if (it == atlases.end()) {
                    auto atlas = te::assets::loadDds(models.value().texture);
                    if (!atlas) {
                        TE_LOG_WARN("app", "{}", atlas.error().message);
                        continue;
                    }
                    it = atlases.emplace(models.value().texture,
                                         renderer.createMaterial({.albedo = renderer.createTexture(atlas.value(), "trees")})).first;
                    if (auto rgba = te::assets::decodeRgba8(atlas.value())) {
                        decoded[models.value().texture] = {std::move(rgba).value(), atlas.value().width, atlas.value().height};
                    }
                }
                for (const TreeModel& m : models.value().models) {
                    const auto kind = static_cast<std::size_t>(std::min(m.kind, te::world::kTreeVariants - 1));
                    m_treesByKind[kind].push_back(static_cast<u32>(m_treeMeshes.size()));
                    m_treeMeshes.push_back(renderer.createMesh(m.mesh, m.name, it->second));
                    cpuModels.emplace_back(m, models.value().texture);
                }
            }
        }
    }
    std::vector<ImpostorSource> sources;
    std::vector<std::size_t> sourceKind;
    for (std::size_t kind = 0; kind < m_treesByKind.size(); ++kind) {
        if (kind == te::world::kGrassVariant) continue;
        std::size_t taken = 0;
        for (const auto& [model, atlasPath] : cpuModels) {
            const auto k = static_cast<std::size_t>(std::min(model.kind, te::world::kTreeVariants - 1));
            const auto d = decoded.find(atlasPath);
            if (k != kind || d == decoded.end() || taken >= kImpostorsPerKind) continue;
            sources.push_back({&model, &d->second.rgba, d->second.width, d->second.height});
            sourceKind.push_back(kind);
            ++taken;
        }
    }
    if (!sources.empty()) {
        ImpostorBake bake = bakeImpostors(sources);
        const te::render::MaterialHandle mat = renderer.createMaterial({.albedo = renderer.createTexture(bake.texture, "tree_impostors")});
        for (std::size_t i = 0; i < bake.meshes.size(); ++i) {
            m_impostorsByKind[sourceKind[i]].push_back(static_cast<u32>(m_impostorMeshes.size()));
            m_impostorMeshes.push_back(renderer.createMesh(bake.meshes[i], "tree_impostor", mat));
        }
    }
    for (std::size_t v = 0; v < m_treesByKind.size(); ++v) {
        if (!m_treesByKind[v].empty() || v == te::world::kGrassVariant) continue;
        m_treesByKind[v].push_back(static_cast<u32>(m_treeMeshes.size()));
        m_treeMeshes.push_back(renderer.createMesh(treeMesh(static_cast<int>(v)), "tree" + std::to_string(v), m_palette));
    }
}

void SceneryVisuals::loadFenceModels(te::render::Renderer& renderer, const std::filesystem::path& assetsDir) {
    const std::filesystem::path dir = findAsset(assetsDir, "fence", "fences.txt").parent_path();
    std::ifstream in(dir / "fences.txt");
    if (!in) {
        TE_LOG_WARN("app", "{}: missing (using simple fences)", (dir / "fences.txt").string());
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        int kind = -1;
        std::string name;
        double x0 = 0.0, x1 = 0.0;
        if (!(ss >> kind >> name >> x0 >> x1) || kind < 0 || kind >= te::world::kFenceKinds || x1 - x0 < 0.1) {
            TE_LOG_WARN("app", "fences.txt: bad line '{}'", line);
            continue;
        }
        auto model = renderer.loadModel(dir / name / (name + ".glb"));
        if (!model) {
            TE_LOG_WARN("app", "fence {}: {}", name, model.error().message);
            continue;
        }
        m_fenceModels[static_cast<std::size_t>(kind)] = {std::move(model).value(), x0, x1};
    }
}

void SceneryVisuals::clear(te::render::Renderer& renderer) {
    for (auto set : m_sets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_meshes) renderer.destroyMesh(mesh);
    m_sets.clear();
    m_meshes.clear();
    const u32 zoneTrees = m_stats.zoneTrees;
    const u32 fencePieces = m_stats.fencePieces;
    m_stats = {};
    m_stats.zoneTrees = zoneTrees;
    m_stats.fencePieces = fencePieces;
}

void SceneryVisuals::rebuild(te::render::Renderer& renderer, const te::world::Scenery& scenery,
                             const te::rail::TrackNetwork& track, std::span<const te::world::Connector> connectors,
                             const std::filesystem::path& assetsDir) {
    clear(renderer);
    if (scenery.empty() && connectors.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);

    // from / to: draw the chunk only while its 256 m cell is that far from the camera (0 = no limit), for LOD.
    auto upload = [&](const MeshData& mesh, const glm::dvec3& origin, te::render::MaterialHandle material, const char* name,
                      double from = 0.0, double to = 0.0) {
        if (mesh.indices.empty()) return;
        const te::render::MeshHandle h = renderer.createMesh(mesh, name, material);
        te::render::Instance inst;
        inst.position = origin;
        m_meshes.push_back(h);
        m_sets.push_back(renderer.createInstanceSet(h, {&inst, 1}, 1024, kChunkSize, 1.0));
        if (from > 0.0 || to > 0.0) renderer.setInstanceSetCellRange(m_sets.back(), from, to);
        ++m_stats.meshes;
        m_stats.triangles += static_cast<u32>(mesh.indices.size() / 3);
    };

    ChunkedMeshes ground;
    const bool hasTerrain = terrainOrNull() != nullptr;
    if (hasTerrain) addTerrainGround(ground, *terrainOrNull(), kGroundY - kTerrainSink);
    for (const te::world::GroundPolygon& g : scenery.ground) {
        if (hasTerrain) break;
        const std::vector<u32> tris = te::world::triangulatePolygon(g.points);
        for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
            addGroundTriangle(ground, g.points[tris[i]], g.points[tris[i + 1]], g.points[tris[i + 2]]);
        }
    }
    // Surroundings: grass a bit lower than the station ground, kSurroundMargin around it, so the tile does not end in the void.
    if (!scenery.ground.empty()) {
        Point2 lo{1e300, 1e300};
        Point2 hi{-1e300, -1e300};
        for (const te::world::GroundPolygon& g : scenery.ground) {
            for (const Point2& p : g.points) {
                lo = {std::min(lo.x, p.x), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.z, p.z)};
            }
        }
        lo = {std::floor((lo.x - kSurroundMargin) / kUvCell) * kUvCell, std::floor((lo.z - kSurroundMargin) / kUvCell) * kUvCell};
        hi = {std::ceil((hi.x + kSurroundMargin) / kUvCell) * kUvCell, std::ceil((hi.z + kSurroundMargin) / kUvCell) * kUvCell};
        if (hasTerrain) {
            addSurroundGrid(ground, lo.x, lo.z, hi.x, hi.z, kSurroundY);
        } else {
            addGroundTriangle(ground, lo, {hi.x, lo.z}, hi, kSurroundY);
            addGroundTriangle(ground, lo, hi, {lo.x, hi.z}, kSurroundY);
        }
    }
    ground.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_grass, "ground"); });

    ChunkedMeshes built;
    for (std::size_t i = 0; i < scenery.roads.size(); ++i) addRoad(built, scenery.roads[i], i);
    built.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_roads, "roads", 0.0, kBuildingLodDistance); });
    {
        ChunkedMeshes crossings;
        addLevelCrossings(crossings, scenery.roads, track);
        crossings.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_paintMaterials[3], "level_crossings"); });
    }
    // Far LOD: roads in one flat palette colour (no texture).
    built.forEach([&](const glm::dvec3& origin, const MeshData& mesh) {
        MeshData flat = mesh;
        for (te::assets::MeshVertex& v : flat.vertices) v.uv = paletteUv(kAsphalt);
        upload(flat, origin, m_palette, "roads_far", kBuildingLodDistance, 0.0);
    });

    BuildingSinks sinks;
    ChunkedMeshes& walls = sinks.walls;
    ChunkedMeshes& roofs = sinks.roofs;
    for (const te::world::Building& b : scenery.buildings) addBuilding(sinks, b);
    walls.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_facades, "walls", 0.0, kBuildingLodDistance); });
    roofs.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_roofs, "roofs", 0.0, kBuildingLodDistance); });
    for (std::size_t k = 0; k < sinks.classWalls.size(); ++k) {
        sinks.classWalls[k].forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_classMats[k], "walls_class", 0.0, kBuildingLodDistance); });
    }
    for (std::size_t k = 0; k < sinks.roofKinds.size(); ++k) {
        sinks.roofKinds[k].forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_roofKindMats[k], "roofs_kind", 0.0, kBuildingLodDistance); });
    }
    // Far LOD: walls and roofs of a chunk in one mesh with flat palette colours (one draw, no facade textures).
    ChunkedMeshes farBuildings;
    auto addFlat = [&](const glm::dvec3& origin, const MeshData& mesh, glm::vec2 uv) {
        MeshData& out = farBuildings.at(origin.x + 1.0, origin.z + 1.0);
        const auto base = static_cast<u32>(out.vertices.size());
        for (te::assets::MeshVertex v : mesh.vertices) {
            v.uv = uv;
            out.vertices.push_back(v);
        }
        for (const u32 i : mesh.indices) out.indices.push_back(base + i);
    };
    walls.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { addFlat(origin, mesh, paletteUv(kWall0 + 1)); });
    roofs.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { addFlat(origin, mesh, paletteUv(kRoof)); });
    for (auto& cw : sinks.classWalls) cw.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { addFlat(origin, mesh, paletteUv(kWall0 + 1)); });
    for (auto& rk : sinks.roofKinds) rk.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { addFlat(origin, mesh, paletteUv(kRoof)); });
    farBuildings.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_palette, "buildings_far", kBuildingLodDistance, 0.0); });



    for (const te::world::Connector& c : connectors) {
        if (!m_connectorStrips) break;
        MeshData strip;
        glm::dvec3 origin(0.0);
        if (addConnectorStrip(strip, origin, track, c)) upload(strip, origin, m_palette, "connector");
    }

    m_stats.trees = addTrees(renderer, scenery.trees, m_sets, &m_meshes);
    TE_LOG_INFO("app", "scenery: {} meshes, {} triangles, {} trees, {} connectors", m_stats.meshes, m_stats.triangles,
                m_stats.trees, connectors.size());
}

static void addForestCarpet(ChunkedMeshes& blocks, std::span<const te::world::Tree> list) {
    std::map<std::pair<i64, i64>, int> cells;
    for (const te::world::Tree& t : list) {
        if (t.variant == te::world::kGrassVariant) continue;
        ++cells[{static_cast<i64>(std::floor(t.x / kCarpetCell)), static_cast<i64>(std::floor(t.z / kCarpetCell))}];
    }
    for (const auto& [key, n] : cells) {
        if (n < 2) continue;
        const double x0 = static_cast<double>(key.first) * kCarpetCell, z0 = static_cast<double>(key.second) * kCarpetCell;
        const float top = 7.f + std::min(6.f, static_cast<float>(n) * 0.4f); // ASSUMPTION: denser cells read taller
        MeshData& m = blocks.at(x0 + 1.0, z0 + 1.0);
        const glm::vec3 a = ChunkedMeshes::local(x0, kGroundY + terrainY(x0 + kCarpetCell * 0.5, z0 + kCarpetCell * 0.5), z0);
        const glm::vec3 b = a + glm::vec3(static_cast<float>(kCarpetCell), 0.f, static_cast<float>(kCarpetCell));
        const glm::vec2 uv = paletteUv(kCrown1);
        auto quad = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, glm::vec3 n) {
            const auto base = static_cast<u32>(m.vertices.size());
            for (const glm::vec3& p : {p0, p1, p2, p3}) m.vertices.push_back({p, n, uv});
            if (glm::dot(glm::cross(p1 - p0, p2 - p0), n) >= 0.f) {
                m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            } else {
                m.indices.insert(m.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
            }
        };
        const float y0 = a.y + 1.f, y1 = a.y + top;
        quad({a.x, y1, a.z}, {a.x, y1, b.z}, {b.x, y1, b.z}, {b.x, y1, a.z}, {0.f, 1.f, 0.f});
        quad({a.x, y0, a.z}, {a.x, y1, a.z}, {b.x, y1, a.z}, {b.x, y0, a.z}, {0.f, 0.f, -1.f});
        quad({b.x, y0, b.z}, {b.x, y1, b.z}, {a.x, y1, b.z}, {a.x, y0, b.z}, {0.f, 0.f, 1.f});
        quad({a.x, y0, b.z}, {a.x, y1, b.z}, {a.x, y1, a.z}, {a.x, y0, a.z}, {-1.f, 0.f, 0.f});
        quad({b.x, y0, a.z}, {b.x, y1, a.z}, {b.x, y1, b.z}, {b.x, y0, b.z}, {1.f, 0.f, 0.f});
    }
}

void SceneryVisuals::treeInstances(std::span<const te::world::Tree> list, std::vector<std::vector<te::render::Instance>>& trees,
                                   std::vector<std::vector<te::render::Instance>>& impostors) const {
    trees.assign(m_treeMeshes.size(), {});
    impostors.assign(m_impostorMeshes.size(), {});
    for (const te::world::Tree& t : list) {
        const u32 h = hashPoint(t.x, t.z) ^ kTreeSeed * 0x9e3779b9u;
        const u32 h2 = hashPoint(t.z + 0.37, t.x - 0.71) ^ kTreeSeed;
        const auto& kind = m_treesByKind[std::min<std::size_t>(t.variant, m_treesByKind.size() - 1)];
        if (kind.empty()) continue;
        te::render::Instance inst;
        inst.position = {t.x, kGroundY + terrainY(t.x, t.z), t.z};
        inst.rotation = glm::angleAxis(unit(h) * static_cast<float>(kTwoPi), glm::vec3(0.f, 1.f, 0.f));
        const float size = 0.75f + 0.5f * unit(h >> 16);
        const float stretch = 0.9f + 0.2f * unit(h2 >> 16);
        inst.scale = glm::vec3(size, size * stretch, size);
        const auto shade = static_cast<u8>(210 + (h2 & 0xffffu) % 46u);
        inst.color = te::render::rgba(shade, shade, shade);
        trees[kind[(h2 >> 5) % kind.size()]].push_back(inst);
        const auto& far = m_impostorsByKind[std::min<std::size_t>(t.variant, m_impostorsByKind.size() - 1)];
        if (!far.empty()) impostors[far[(h2 >> 5) % far.size()]].push_back(inst);
    }
}

void SceneryVisuals::uploadTreeSets(te::render::Renderer& renderer, const std::vector<std::vector<te::render::Instance>>& trees,
                                    const std::vector<std::vector<te::render::Instance>>& impostors,
                                    std::vector<te::render::InstanceSetHandle>& sets, bool carpet, u32* count) const {
    std::vector<bool> grass(m_treeMeshes.size(), false);
    for (u32 m : m_treesByKind[te::world::kGrassVariant]) grass[m] = true;
    const bool lod = !m_impostorMeshes.empty();
    for (std::size_t m = 0; m < trees.size() && m < m_treeMeshes.size(); ++m) {
        if (trees[m].empty()) continue;
        if (grass[m]) {
            sets.push_back(renderer.createInstanceSet(m_treeMeshes[m], trees[m], 4096, kGrassCell, 1.0));
            renderer.setInstanceSetCellRange(sets.back(), 0.0, kGrassDistance);
            continue;
        }
        sets.push_back(renderer.createInstanceSet(m_treeMeshes[m], trees[m], 8192, kTreeCell, kTreeDistanceScale));
        if (lod) renderer.setInstanceSetCellRange(sets.back(), 0.0, kImpostorDistance);
        if (count) *count += static_cast<u32>(trees[m].size());
    }
    for (std::size_t m = 0; m < impostors.size() && m < m_impostorMeshes.size(); ++m) {
        if (impostors[m].empty()) continue;
        sets.push_back(renderer.createInstanceSet(m_impostorMeshes[m], impostors[m], 8192, kTreeCell, kImpostorDistanceScale));
        renderer.setInstanceSetCellRange(sets.back(), kImpostorDistance, carpet ? m_carpetDistance : 0.0);
    }
}

u32 SceneryVisuals::addTrees(te::render::Renderer& renderer, std::span<const te::world::Tree> list,
                             std::vector<te::render::InstanceSetHandle>& sets, std::vector<te::render::MeshHandle>* carpet) {
    std::vector<std::vector<te::render::Instance>> trees, impostors;
    treeInstances(list, trees, impostors);
    u32 count = 0;
    uploadTreeSets(renderer, trees, impostors, sets, carpet != nullptr, &count);
    if (carpet) {
        ChunkedMeshes blocks;
        addForestCarpet(blocks, list);
        blocks.forEach([&](const glm::dvec3& origin, const MeshData& mesh) {
            if (mesh.indices.empty()) return;
            const te::render::MeshHandle h = renderer.createMesh(mesh, "forest_far", m_palette);
            carpet->push_back(h);
            te::render::Instance inst;
            inst.position = origin;
            sets.push_back(renderer.createInstanceSet(h, {&inst, 1}, 1024, kChunkSize, 1.0));
            renderer.setInstanceSetCellRange(sets.back(), m_carpetDistance, 0.0);
        });
    }
    return count;
}

void SceneryVisuals::rebuildPaint(te::render::Renderer& renderer, std::span<const te::world::PaintCell> paint,
                                  const std::filesystem::path& assetsDir) {
    for (auto set : m_paintSets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_paintMeshes) renderer.destroyMesh(mesh);
    m_paintSets.clear();
    m_paintMeshes.clear();
    if (paint.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);
    std::array<ChunkedMeshes, te::world::kPaintMaterials> chunks;
    for (std::size_t i = 0; i < paint.size();) {
        const te::world::PaintCell& a = paint[i];
        std::size_t n = 1;
        while (i + n < paint.size() && paint[i + n].z == a.z && paint[i + n].material == a.material &&
               paint[i + n].x == a.x + static_cast<int>(n))
            ++n;
        i += n;
        if (a.material < 1 || a.material > te::world::kPaintMaterials) continue;
        ChunkedMeshes& c = chunks[a.material - 1u];
        const Point2 lo{static_cast<double>(a.x), static_cast<double>(a.z)};
        const Point2 hi{lo.x + static_cast<double>(n), lo.z + 1.0};
        addGroundTriangle(c, lo, {hi.x, lo.z}, hi, kPaintY);
        addGroundTriangle(c, lo, hi, {lo.x, hi.z}, kPaintY);
    }
    for (std::size_t m = 0; m < chunks.size(); ++m) {
        chunks[m].forEach([&](const glm::dvec3& origin, const MeshData& mesh) {
            if (mesh.indices.empty()) return;
            const te::render::MeshHandle h = renderer.createMesh(mesh, "ground_paint", m_paintMaterials[m]);
            te::render::Instance inst;
            inst.position = origin;
            m_paintMeshes.push_back(h);
            m_paintSets.push_back(renderer.createInstanceSet(h, {&inst, 1}));
        });
    }
}

void SceneryVisuals::rebuildFences(te::render::Renderer& renderer, std::span<const te::world::Fence> fences,
                                   const std::filesystem::path& assetsDir) {
    for (auto set : m_fenceSets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_fenceMeshes) renderer.destroyMesh(mesh);
    m_fenceSets.clear();
    m_fenceMeshes.clear();
    m_stats.fencePieces = 0;
    if (fences.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);
    ChunkedMeshes fenceSolid;
    ChunkedMeshes fenceWire;
    std::array<std::vector<te::render::Instance>, te::world::kFenceKinds> fencePieces;
    for (const te::world::Fence& f : fences) {
        const auto kind = static_cast<std::size_t>(std::clamp(f.kind, 0, te::world::kFenceKinds - 1));
        const FenceModel& fm = m_fenceModels[kind];
        if (fm.model.parts.empty()) addFence(fenceSolid, fenceWire, f);
        else addFenceInstances(fencePieces[kind], f, fm.x0, fm.x1);
    }
    for (std::size_t k = 0; k < fencePieces.size(); ++k) {
        if (fencePieces[k].empty()) continue;
        for (te::render::MeshHandle part : m_fenceModels[k].model.parts)
            m_fenceSets.push_back(renderer.createInstanceSet(part, fencePieces[k], 512, 64.0, kFenceDistanceScale));
        m_stats.fencePieces += static_cast<u32>(fencePieces[k].size());
    }
    auto upload = [&](const MeshData& mesh, const glm::dvec3& origin, te::render::MaterialHandle material, const char* name) {
        if (mesh.indices.empty()) return;
        const te::render::MeshHandle h = renderer.createMesh(mesh, name, material);
        te::render::Instance inst;
        inst.position = origin;
        m_fenceMeshes.push_back(h);
        m_fenceSets.push_back(renderer.createInstanceSet(h, {&inst, 1}));
    };
    fenceSolid.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_palette, "fences"); });
    fenceWire.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_fenceMesh, "fence_mesh"); });
}

void SceneryVisuals::rebuildGrass(te::render::Renderer& renderer, std::span<const te::world::Tree> tufts,
                                  const std::filesystem::path& assetsDir) {
    for (auto set : m_grassSets) renderer.destroyInstanceSet(set);
    m_grassSets.clear();
    if (tufts.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);
    addTrees(renderer, tufts, m_grassSets);
}

void SceneryVisuals::rebuildZoneTrees(te::render::Renderer& renderer, std::span<const te::world::Tree> trees,
                                      const std::filesystem::path& assetsDir) {
    for (auto set : m_zoneSets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_zoneMeshes) renderer.destroyMesh(mesh);
    m_zoneSets.clear();
    m_zoneMeshes.clear();
    m_stats.zoneTrees = 0;
    if (trees.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);
    m_stats.zoneTrees = addTrees(renderer, trees, m_zoneSets, &m_zoneMeshes);
}

te::render::MaterialHandle SceneryVisuals::chunkMaterial(int index) const {
    if (index >= 100) {
        const auto k = static_cast<std::size_t>(index - 100);
        return k < m_classMats.size() ? m_classMats[k] : m_facades;
    }
    if (index >= 40) {
        const auto k = static_cast<std::size_t>(index - 40);
        return k < m_roofKindMats.size() ? m_roofKindMats[k] : m_roofs;
    }
    switch (index) {
    case 0: return m_grass;
    case 1: return m_palette;
    case 2: return m_roads;
    case 3: return m_facades;
    case 4: return m_roofs;
    case 5: return m_fenceMesh;
    default: return m_paintMaterials[static_cast<std::size_t>(std::clamp(index - 6, 0, te::world::kPaintMaterials - 1))];
    }
}

void SceneryVisuals::prepareChunks(te::render::Renderer& renderer, const std::filesystem::path& assetsDir) {
    if (!m_shared) createShared(renderer, assetsDir);
}

SceneryChunkBuild SceneryVisuals::buildChunk(const SceneryChunkSource& src, const te::rail::TrackNetwork& track, int cx, int cz,
                                             std::span<const te::world::Tree> extraTrees) const {
    SceneryChunkBuild out;
    auto take = [&](ChunkedMeshes& chunks, int material, const char* name, double from = 0.0, double to = 0.0) {
        chunks.forEach([&](const glm::dvec3& origin, MeshData& mesh) {
            if (mesh.indices.empty()) return;
            out.meshes.push_back({std::move(mesh), origin, material, name, from, to});
        });
    };
    const double x0 = static_cast<double>(cx) * kStreamChunk, z0 = static_cast<double>(cz) * kStreamChunk;
    const auto cells = static_cast<i64>(kStreamChunk / kUvCell);
    const CellLimit limit{cx * cells, cx * cells + cells - 1, cz * cells, cz * cells + cells - 1};

    ChunkedMeshes ground;
    if (terrainOrNull()) addTerrainGround(ground, *terrainOrNull(), kGroundY - kTerrainSink, limit);
    else for (const auto& t : src.ground) addGroundTriangle(ground, t[0], t[1], t[2], kGroundY, limit);
    const Point2 a{x0, z0}, b{x0 + kStreamChunk, z0}, c{x0 + kStreamChunk, z0 + kStreamChunk}, d{x0, z0 + kStreamChunk};
    if (terrainOrNull()) {
        addSurroundGrid(ground, x0, z0, x0 + kStreamChunk, z0 + kStreamChunk, kSurroundY, limit);
    } else {
        addGroundTriangle(ground, a, b, c, kSurroundY, limit);
        addGroundTriangle(ground, a, c, d, kSurroundY, limit);
    }
    take(ground, 0, "ground");

    std::array<ChunkedMeshes, te::world::kPaintMaterials> paint;
    for (std::size_t i = 0; i < src.paint.size();) {
        const te::world::PaintCell& p = src.paint[i];
        std::size_t n = 1;
        while (i + n < src.paint.size() && src.paint[i + n].z == p.z && src.paint[i + n].material == p.material &&
               src.paint[i + n].x == p.x + static_cast<int>(n))
            ++n;
        i += n;
        if (p.material < 1 || p.material > te::world::kPaintMaterials) continue;
        const Point2 lo{static_cast<double>(p.x), static_cast<double>(p.z)};
        const Point2 hi{lo.x + static_cast<double>(n), lo.z + 1.0};
        addGroundTriangle(paint[p.material - 1u], lo, {hi.x, lo.z}, hi, kPaintY);
        addGroundTriangle(paint[p.material - 1u], lo, hi, {lo.x, hi.z}, kPaintY);
    }
    for (int m = 0; m < te::world::kPaintMaterials; ++m) take(paint[static_cast<std::size_t>(m)], 6 + m, "ground_paint");

    ChunkedMeshes built;
    std::vector<te::world::Road> roads;
    roads.reserve(src.roads.size());
    for (const auto& [road, index] : src.roads) {
        addRoad(built, road, index);
        roads.push_back(road);
    }
    built.forEach([&](const glm::dvec3& origin, MeshData& mesh) {
        if (mesh.indices.empty()) return;
        MeshData flat = mesh;
        for (te::assets::MeshVertex& v : flat.vertices) v.uv = paletteUv(kAsphalt);
        out.meshes.push_back({std::move(flat), origin, 1, "roads_far", kBuildingLodDistance, 0.0});
    });
    take(built, 2, "roads", 0.0, kBuildingLodDistance);
    ChunkedMeshes crossings;
    addLevelCrossings(crossings, roads, track);
    take(crossings, 6 + 3, "level_crossings");

    ChunkedMeshes farBuildings;
    BuildingSinks sinks;
    ChunkedMeshes& walls = sinks.walls;
    ChunkedMeshes& roofs = sinks.roofs;
    for (const te::world::Building& bld : src.buildings) addBuilding(sinks, bld);
    auto addFlat = [&](const glm::dvec3& origin, const MeshData& mesh, glm::vec2 uv) {
        MeshData& m = farBuildings.at(origin.x + 1.0, origin.z + 1.0);
        const auto base = static_cast<u32>(m.vertices.size());
        for (te::assets::MeshVertex v : mesh.vertices) {
            v.uv = uv;
            m.vertices.push_back(v);
        }
        for (const u32 i : mesh.indices) m.indices.push_back(base + i);
    };
    walls.forEach([&](const glm::dvec3& origin, MeshData& mesh) { addFlat(origin, mesh, paletteUv(kWall0 + 1)); });
    roofs.forEach([&](const glm::dvec3& origin, MeshData& mesh) { addFlat(origin, mesh, paletteUv(kRoof)); });
    for (auto& cw : sinks.classWalls) cw.forEach([&](const glm::dvec3& origin, MeshData& mesh) { addFlat(origin, mesh, paletteUv(kWall0 + 1)); });
    for (auto& rk : sinks.roofKinds) rk.forEach([&](const glm::dvec3& origin, MeshData& mesh) { addFlat(origin, mesh, paletteUv(kRoof)); });
    take(farBuildings, 1, "buildings_far", kBuildingLodDistance, 0.0);
    take(walls, 3, "walls", 0.0, kBuildingLodDistance);
    take(roofs, 4, "roofs", 0.0, kBuildingLodDistance);
    for (std::size_t k = 0; k < sinks.classWalls.size(); ++k) take(sinks.classWalls[k], 100 + static_cast<int>(k), "walls_class", 0.0, kBuildingLodDistance);
    for (std::size_t k = 0; k < sinks.roofKinds.size(); ++k) take(sinks.roofKinds[k], 40 + static_cast<int>(k), "roofs_kind", 0.0, kBuildingLodDistance);

    std::vector<te::world::Tree> trees;
    trees.reserve(src.trees.size() + extraTrees.size());
    trees.insert(trees.end(), src.trees.begin(), src.trees.end());
    trees.insert(trees.end(), extraTrees.begin(), extraTrees.end());
    treeInstances(trees, out.trees, out.impostors);
    ChunkedMeshes carpet;
    addForestCarpet(carpet, trees);
    take(carpet, 1, "forest_far", m_carpetDistance, 0.0);

    ChunkedMeshes fenceSolid, fenceWire;
    for (const te::world::Fence& f : src.fences) {
        const auto kind = static_cast<std::size_t>(std::clamp(f.kind, 0, te::world::kFenceKinds - 1));
        const FenceModel& fm = m_fenceModels[kind];
        if (fm.model.parts.empty()) addFence(fenceSolid, fenceWire, f);
        else addFenceInstances(out.fencePieces[kind], f, fm.x0, fm.x1);
    }
    take(fenceSolid, 1, "fences");
    take(fenceWire, 5, "fence_mesh");
    return out;
}

SceneryChunkBuild SceneryVisuals::buildFarChunk(const SceneryChunkSource& src, int cx, int cz) const {
    SceneryChunkBuild out;
    auto take = [&](ChunkedMeshes& chunks, int material, const char* name) {
        chunks.forEach([&](const glm::dvec3& origin, MeshData& mesh) {
            if (mesh.indices.empty()) return;
            out.meshes.push_back({std::move(mesh), origin, material, name, 0.0, 0.0});
        });
    };
    const double x0 = static_cast<double>(cx) * kStreamChunk, z0 = static_cast<double>(cz) * kStreamChunk;
    const auto cells = static_cast<i64>(kStreamChunk / kUvCell);
    const CellLimit limit{cx * cells, cx * cells + cells - 1, cz * cells, cz * cells + cells - 1};
    ChunkedMeshes ground;
    const Point2 a{x0, z0}, b{x0 + kStreamChunk, z0}, c{x0 + kStreamChunk, z0 + kStreamChunk}, d{x0, z0 + kStreamChunk};
    addGroundTriangle(ground, a, b, c, kSurroundY, limit);
    addGroundTriangle(ground, a, c, d, kSurroundY, limit);
    take(ground, 0, "ground_far");

    ChunkedMeshes flat;
    auto addFlat = [&](ChunkedMeshes& from, glm::vec2 uv) {
        from.forEach([&](const glm::dvec3& origin, MeshData& mesh) {
            MeshData& m = flat.at(origin.x + 1.0, origin.z + 1.0);
            const auto base = static_cast<u32>(m.vertices.size());
            for (te::assets::MeshVertex v : mesh.vertices) {
                v.uv = uv;
                m.vertices.push_back(v);
            }
            for (const u32 i : mesh.indices) m.indices.push_back(base + i);
        });
    };
    ChunkedMeshes roads;
    for (const auto& [road, index] : src.roads) addRoad(roads, road, index);
    addFlat(roads, paletteUv(kAsphalt));
    BuildingSinks sinks;
    for (const te::world::Building& bld : src.buildings) addBuilding(sinks, bld);
    addFlat(sinks.walls, paletteUv(kWall0 + 1));
    addFlat(sinks.roofs, paletteUv(kRoof));
    for (auto& cw : sinks.classWalls) addFlat(cw, paletteUv(kWall0 + 1));
    for (auto& rk : sinks.roofKinds) addFlat(rk, paletteUv(kRoof));
    addForestCarpet(flat, src.trees);
    const glm::vec2 crown = paletteUv(kCrown1);
    for (const te::world::VegetationZone& z : src.zones) {
        if (z.density <= kFarForestDensity || z.points.size() < 3) continue;
        MeshData& m = flat.at(z.points[0].x, z.points[0].z);
        const glm::dvec3 origin = ChunkedMeshes::origin(z.points[0].x, z.points[0].z);
        const float top = static_cast<float>(kGroundY + kFarForestHeight), bottom = static_cast<float>(kGroundY);
        const std::vector<u32> tris = te::world::triangulatePolygon(z.points);
        const auto base = static_cast<u32>(m.vertices.size());
        for (const Point2& p : z.points) m.vertices.push_back({relative(p, top, origin), {0.f, 1.f, 0.f}, crown});
        for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
            const glm::vec3 p0 = m.vertices[base + tris[i]].position, p1 = m.vertices[base + tris[i + 1]].position,
                            p2 = m.vertices[base + tris[i + 2]].position;
            if (glm::cross(p1 - p0, p2 - p0).y >= 0.f) m.indices.insert(m.indices.end(), {base + tris[i], base + tris[i + 1], base + tris[i + 2]});
            else m.indices.insert(m.indices.end(), {base + tris[i], base + tris[i + 2], base + tris[i + 1]});
        }
        for (std::size_t i = 0; i < z.points.size(); ++i) {
            const Point2& p = z.points[i];
            const Point2& q = z.points[(i + 1) % z.points.size()];
            const glm::vec3 e(static_cast<float>(q.x - p.x), 0.f, static_cast<float>(q.z - p.z));
            if (glm::length(e) < 1e-3f) continue;
            const glm::vec3 n = glm::normalize(glm::vec3(e.z, 0.f, -e.x));
            const auto s = static_cast<u32>(m.vertices.size());
            m.vertices.push_back({relative(p, bottom, origin), n, crown});
            m.vertices.push_back({relative(q, bottom, origin), n, crown});
            m.vertices.push_back({relative(q, top, origin), n, crown});
            m.vertices.push_back({relative(p, top, origin), n, crown});
            m.indices.insert(m.indices.end(), {s, s + 1, s + 2, s, s + 2, s + 3, s, s + 2, s + 1, s, s + 3, s + 2});
        }
    }
    take(flat, 1, "scenery_far");
    return out;
}

void SceneryVisuals::uploadMesh(te::render::Renderer& renderer, SceneryChunkBuild::Mesh& m, SceneryChunkGpu& gpu) const {
    const te::render::MeshHandle h = renderer.createMesh(m.mesh, m.name, chunkMaterial(m.material));
    te::render::Instance inst;
    inst.position = m.origin;
    gpu.meshes.push_back(h);
    gpu.sets.push_back(renderer.createInstanceSet(h, {&inst, 1}, 1024, kChunkSize, 1.0));
    if (m.from > 0.0 || m.to > 0.0) renderer.setInstanceSetCellRange(gpu.sets.back(), m.from, m.to);
    m.mesh = {};
}

void SceneryVisuals::uploadInstances(te::render::Renderer& renderer, SceneryChunkBuild& build, SceneryChunkGpu& gpu) const {
    uploadTreeSets(renderer, build.trees, build.impostors, gpu.sets, true, nullptr);
    for (std::size_t k = 0; k < build.fencePieces.size(); ++k) {
        if (build.fencePieces[k].empty()) continue;
        for (te::render::MeshHandle part : m_fenceModels[k].model.parts)
            gpu.sets.push_back(renderer.createInstanceSet(part, build.fencePieces[k], 512, 64.0, kFenceDistanceScale));
    }
}

SceneryChunkGpu SceneryVisuals::uploadChunk(te::render::Renderer& renderer, SceneryChunkBuild& build) {
    SceneryChunkGpu gpu;
    for (SceneryChunkBuild::Mesh& m : build.meshes) uploadMesh(renderer, m, gpu);
    uploadInstances(renderer, build, gpu);
    return gpu;
}

void SceneryVisuals::destroyChunk(te::render::Renderer& renderer, SceneryChunkGpu& gpu) {
    for (auto set : gpu.sets) renderer.destroyInstanceSet(set);
    for (auto mesh : gpu.meshes) renderer.destroyMesh(mesh);
    gpu.sets.clear();
    gpu.meshes.clear();
}

} // namespace game
