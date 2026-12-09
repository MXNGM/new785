#include "scenery_visuals.hpp"

#include "scenery_textures.hpp"
#include "tree_models.hpp"

#include "te/assets/texture_data.hpp"
#include "te/core/log.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <map>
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
constexpr double kStripY = -0.01;
constexpr double kRoadY = 0.01;
constexpr double kChunkSize = 256.0;
constexpr double kUvCell = 64.0;     // grass UV restarts every cell (half-float UVs stay precise)
constexpr double kUvPerMeter = 0.25; // grass texture repeats every 4 m
constexpr double kTreeDistanceScale = 0.5;
constexpr u32 kTreeSeed = 785; // fixed: the same trees on every load
constexpr double kTwoPi = 6.283185307179586;

// One texel per colour: trees, walls and roofs share one material and one texture.
enum PaletteEntry : int { kTrunk, kCrown0, kCrown1, kCrown2, kWall0, kRoof = kWall0 + 4, kAsphalt, kGravel, kPaletteSize = 16 };
constexpr std::array<std::array<u8, 3>, 11> kPaletteColors{{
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
}};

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

glm::vec3 relative(const Point2& p, double y, const glm::dvec3& origin) {
    return {static_cast<float>(p.x - origin.x), static_cast<float>(y - origin.y), static_cast<float>(p.z - origin.z)};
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

void addGroundTriangle(ChunkedMeshes& chunks, const Point2& a, const Point2& b, const Point2& c) {
    const auto x0 = static_cast<i64>(std::floor(std::min({a.x, b.x, c.x}) / kUvCell));
    const auto x1 = static_cast<i64>(std::floor(std::max({a.x, b.x, c.x}) / kUvCell));
    const auto z0 = static_cast<i64>(std::floor(std::min({a.z, b.z, c.z}) / kUvCell));
    const auto z1 = static_cast<i64>(std::floor(std::max({a.z, b.z, c.z}) / kUvCell));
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
            for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
                addTriangle(mesh, relative(poly[0], kGroundY, origin), relative(poly[i], kGroundY, origin),
                            relative(poly[i + 1], kGroundY, origin), up, uv(poly[0]), uv(poly[i]), uv(poly[i + 1]));
            }
        }
    }
}

// roads.dds: rows 0..63 a two-lane road, 64..127 a four-lane one; lanes run along u.
constexpr double kFourLaneWidth = 8.0; // OSM primary and wider
constexpr double kTwoLaneWidth = 5.0;  // narrower ways get plain asphalt (a strip without markings)

void addRoad(ChunkedMeshes& chunks, const te::world::Road& road) {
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
    float vLeft = 0.5f + inset, vRight = 1.f - inset; // four lanes
    double metersPerU = road.width;
    if (road.width < kTwoLaneWidth) {
        vLeft = 0.06f;
        vRight = 0.2f;
        metersPerU = 2.0 * road.width / 0.14;
    } else if (road.width < kFourLaneWidth) {
        vLeft = inset;
        vRight = 0.5f - inset;
        metersPerU = 2.0 * road.width;
    }
    auto at = [&](const glm::dvec2& p) { return relative({p.x, p.y}, kRoadY, origin); };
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
}

// Facade atlas (assets/mods/scenery/buildings/facades.dds): one 3 m bay wide, kFacadeStyles styles stacked;
// each style is an upper floor band over a ground floor band. Style and floor count come from the
// footprint, so a building looks the same on every load.
constexpr int kFacadeStyles = 8;
constexpr double kBayWidth = 3.0;
constexpr double kFloorHeight = 3.2;
constexpr float kFacadeTexels = 512.f;
constexpr double kRoofUvPerMeter = 0.2;

void addBuilding(ChunkedMeshes& walls, ChunkedMeshes& roofs, const te::world::Building& b) {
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
    const double bottom = kGroundY - 0.1;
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
    const std::filesystem::path grassPath = assetsDir / "mods" / "scenery" / "grass.dds";
    auto grass = te::assets::loadDds(grassPath);
    if (!grass) TE_LOG_WARN("app", "{} (using plain green)", grass.error().message);
    const te::rhi::TextureHandle grassTex = renderer.createTexture(
        grass ? grass.value() : te::assets::solidColorTexture(72, 104, 44), "grass");
    m_grass = renderer.createMaterial({.albedo = grassTex, .macro = 1.f});
    m_palette = renderer.createMaterial({.albedo = renderer.createTexture(paletteTexture(), "scenery_palette")});
    m_roads = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "roads.dds", 80, 80, 78)});
    renderer.setMacroTexture(loadSceneryTexture(renderer, assetsDir, "noise.dds", 128, 128, 128));
    m_facades = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "buildings/facades.dds", 200, 190, 175)});
    m_roofs = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "buildings/roofs.dds", 90, 88, 85)});
    const std::filesystem::path treesPath = assetsDir / "mods" / "scenery" / "trees" / "trees.txt";
    auto models = loadTreeModels(treesPath);
    auto atlas = models ? te::assets::loadDds(models.value().texture) : te::Result<te::assets::TextureData>(models.error());
    if (models && atlas) {
        m_treeAtlas = renderer.createMaterial({.albedo = renderer.createTexture(atlas.value(), "trees")});
        for (const TreeModel& m : models.value().models) {
            const auto kind = static_cast<std::size_t>(std::min(m.kind, te::world::kTreeVariants - 1));
            m_treesByKind[kind].push_back(static_cast<u32>(m_treeMeshes.size()));
            m_treeMeshes.push_back(renderer.createMesh(m.mesh, m.name, m_treeAtlas));
        }
    } else {
        TE_LOG_WARN("app", "{} (using simple trees)", models ? atlas.error().message : models.error().message);
    }
    for (std::size_t v = 0; v < m_treesByKind.size(); ++v) {
        if (!m_treesByKind[v].empty()) continue;
        m_treesByKind[v].push_back(static_cast<u32>(m_treeMeshes.size()));
        m_treeMeshes.push_back(renderer.createMesh(treeMesh(static_cast<int>(v)), "tree" + std::to_string(v), m_palette));
    }
}

void SceneryVisuals::clear(te::render::Renderer& renderer) {
    for (auto set : m_sets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_meshes) renderer.destroyMesh(mesh);
    m_sets.clear();
    m_meshes.clear();
    m_stats = {};
}

void SceneryVisuals::rebuild(te::render::Renderer& renderer, const te::world::Scenery& scenery,
                             const te::rail::TrackNetwork& track, std::span<const te::world::Connector> connectors,
                             const std::filesystem::path& assetsDir) {
    clear(renderer);
    if (scenery.empty() && connectors.empty()) return;
    if (!m_shared) createShared(renderer, assetsDir);

    auto upload = [&](const MeshData& mesh, const glm::dvec3& origin, te::render::MaterialHandle material, const char* name) {
        if (mesh.indices.empty()) return;
        const te::render::MeshHandle h = renderer.createMesh(mesh, name, material);
        te::render::Instance inst;
        inst.position = origin;
        m_meshes.push_back(h);
        m_sets.push_back(renderer.createInstanceSet(h, {&inst, 1}));
        ++m_stats.meshes;
        m_stats.triangles += static_cast<u32>(mesh.indices.size() / 3);
    };

    ChunkedMeshes ground;
    for (const te::world::GroundPolygon& g : scenery.ground) {
        const std::vector<u32> tris = te::world::triangulatePolygon(g.points);
        for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
            addGroundTriangle(ground, g.points[tris[i]], g.points[tris[i + 1]], g.points[tris[i + 2]]);
        }
    }
    ground.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_grass, "ground"); });

    ChunkedMeshes built;
    for (const te::world::Road& r : scenery.roads) addRoad(built, r);
    built.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_roads, "roads"); });

    ChunkedMeshes walls;
    ChunkedMeshes roofs;
    for (const te::world::Building& b : scenery.buildings) addBuilding(walls, roofs, b);
    walls.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_facades, "walls"); });
    roofs.forEach([&](const glm::dvec3& origin, const MeshData& mesh) { upload(mesh, origin, m_roofs, "roofs"); });

    for (const te::world::Connector& c : connectors) {
        MeshData strip;
        glm::dvec3 origin(0.0);
        if (addConnectorStrip(strip, origin, track, c)) upload(strip, origin, m_palette, "connector");
    }

    std::vector<std::vector<te::render::Instance>> trees(m_treeMeshes.size());
    for (const te::world::Tree& t : scenery.trees) {
        const u32 h = hashPoint(t.x, t.z) ^ kTreeSeed * 0x9e3779b9u;
        const u32 h2 = hashPoint(t.z + 0.37, t.x - 0.71) ^ kTreeSeed;
        const auto& kind = m_treesByKind[std::min<std::size_t>(t.variant, m_treesByKind.size() - 1)];
        te::render::Instance inst;
        inst.position = {t.x, kGroundY, t.z};
        inst.rotation = glm::angleAxis(unit(h) * static_cast<float>(kTwoPi), glm::vec3(0.f, 1.f, 0.f));
        const float size = 0.75f + 0.5f * unit(h >> 16);
        const float stretch = 0.9f + 0.2f * unit(h2 >> 16); // a bit taller or wider
        inst.scale = glm::vec3(size, size * stretch, size);
        const auto shade = static_cast<u8>(210 + (h2 & 0xffffu) % 46u);
        inst.color = te::render::rgba(shade, shade, shade);
        trees[kind[(h2 >> 5) % kind.size()]].push_back(inst);
    }
    for (std::size_t m = 0; m < trees.size(); ++m) {
        if (trees[m].empty()) continue;
        m_sets.push_back(renderer.createInstanceSet(m_treeMeshes[m], trees[m], 1024, 64.0, kTreeDistanceScale));
        m_stats.trees += static_cast<u32>(trees[m].size());
    }
    TE_LOG_INFO("app", "scenery: {} meshes, {} triangles, {} trees, {} connectors", m_stats.meshes, m_stats.triangles,
                m_stats.trees, connectors.size());
}

} // namespace game
