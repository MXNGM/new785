#include "track_visuals.hpp"

#include "scenery_textures.hpp"

#include "te/rail/track_profile.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <map>
#include <span>
#include <string>

namespace game {
namespace {
using te::u32;
using te::render::rgba;

// Cross-section (x = lateral, y = relative to top of rail), all in meters.
constexpr float kRailHeight = 0.10f;
constexpr float kRailHeadWidth = 0.06f;
constexpr float kSleeperThickness = 0.14f;
constexpr float kSleeperWidth = 0.16f;
constexpr double kSleeperSpacing = 0.7;
constexpr float kBallastTop = -0.20f;
constexpr float kBallastBottom = -0.45f;
constexpr float kUvPerMeter = 0.5f; // track textures repeat every 2 m
// bed.dds paints 4 sleepers per repeat, so the bed looks right where the 3D sleepers are culled.
constexpr int kBedSleepersPerRepeat = 4;
constexpr double kSleeperDistanceScale = 1.0; // 3D sleepers as far as everything else (owner: no cut-off line)
constexpr double kTrackLodDistance = 500.0;     // owner: beyond this the track is one flat strip of one colour
constexpr double kCurveSampleStep = 2.0; // meters between rings on curved segments

struct ProfilePoint {
    float x, y;
};

// Extrudes an open profile polyline along the curve. Left -> right over the top
// gives outward normals (-dy, dx).
void extrude(te::render::MeshData& out, const te::rail::TrackSegment& seg, const glm::dvec3& origin,
             std::span<const ProfilePoint> profile, glm::vec2 uvPerMeter = {kUvPerMeter, kUvPerMeter}) {
    const te::rail::CubicCurve& curve = seg.curve;
    const bool canted = seg.cantStart != 0.0 || seg.cantEnd != 0.0;
    const double len = curve.length();
    const int rings = curve.isStraight() && !canted ? 1 : std::max(1, static_cast<int>(std::ceil(len / kCurveSampleStep)));
    float uStart = 0.f;
    for (std::size_t j = 0; j + 1 < profile.size(); ++j) {
        const glm::vec2 a(profile[j].x, profile[j].y);
        const glm::vec2 b(profile[j + 1].x, profile[j + 1].y);
        const float uEnd = uStart + glm::length(b - a) * uvPerMeter.x;
        const glm::vec2 n2 = glm::normalize(glm::vec2(-(b.y - a.y), b.x - a.x));
        const auto base = static_cast<u32>(out.vertices.size());
        for (int i = 0; i <= rings; ++i) {
            const double s = len * i / rings;
            const glm::dvec3 t = curve.tangent(s);
            glm::vec3 right = glm::normalize(glm::vec3(static_cast<float>(-t.z), 0.f, static_cast<float>(t.x)));
            glm::vec3 up(0.f, 1.f, 0.f);
            glm::vec3 p(curve.position(s) - origin);
            if (canted) {
                // The inner rail keeps its height, the outer one rises: roll about the track axis.
                const float roll = static_cast<float>(te::rail::rollAt(seg, s));
                const glm::vec3 r0 = right, u0 = up;
                right = r0 * std::cos(roll) + u0 * std::sin(roll);
                up = u0 * std::cos(roll) - r0 * std::sin(roll);
                p.y += static_cast<float>(std::abs(te::rail::cantAt(seg, s)) * 0.5);
            }
            const glm::vec3 n = right * n2.x + up * n2.y;
            const float v = static_cast<float>(s) * uvPerMeter.y;
            out.vertices.push_back({p + right * a.x + up * a.y, n, {uStart, v}});
            out.vertices.push_back({p + right * b.x + up * b.y, n, {uEnd, v}});
        }
        // Pick the winding whose geometric normal matches the profile normal (CCW = front).
        const glm::vec3 p0 = out.vertices[base].position;
        const glm::vec3 p1 = out.vertices[base + 2].position;
        const glm::vec3 p2 = out.vertices[base + 1].position;
        const bool flip = glm::dot(glm::cross(p1 - p0, p2 - p0), out.vertices[base].normal) < 0.f;
        for (int i = 0; i < rings; ++i) {
            const u32 v0 = base + 2 * i, v1 = v0 + 1, v2 = v0 + 2, v3 = v0 + 3;
            if (!flip) {
                out.indices.insert(out.indices.end(), {v0, v2, v1, v1, v2, v3});
            } else {
                out.indices.insert(out.indices.end(), {v0, v1, v2, v1, v3, v2});
            }
        }
        uStart = uEnd;
    }
}

using Tile = TrackChunkBuild::Tile;
constexpr double kTile = 256.0;

te::render::Instance at(const glm::dvec3& origin, u32 color) {
    te::render::Instance inst;
    inst.position = origin;
    inst.color = color;
    return inst;
}

} // namespace

void TrackVisuals::clear(te::render::Renderer& renderer) {
    for (auto set : m_sets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_meshes) renderer.destroyMesh(mesh);
    m_sets.clear();
    m_meshes.clear();
    m_stats = {};
}

void TrackVisuals::prepare(te::render::Renderer& renderer, const std::filesystem::path& assetsDir) {
    if (!m_shared) {
        m_shared = true;
        m_rail = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "track_rail.dds", 110, 105, 100)});
        m_ballast = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "track_ballast.dds", 125, 118, 105)});
        m_bed = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "track_bed.dds", 125, 118, 105)});
        m_far = renderer.createMaterial({});
        m_sleeper = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "track_sleeper.dds", 150, 148, 145)});
    }
    if (!m_sleeperMesh) m_sleeperMesh = renderer.createMesh(te::render::makeBox(), "sleeper", m_sleeper);
}

void TrackVisuals::addSegment(TrackChunkBuild& out, const te::rail::TrackNetwork& track, te::rail::SegmentId id, bool farOnly) const {
    const auto& segments = track.segments();
    auto& tiles = out.tiles;
    auto& sleepers = out.sleepers;
    const te::rail::TrackSegment& seg = segments[id];
    const glm::dvec3 mid = seg.curve.position(seg.curve.length() * 0.5);
    const std::pair<long long, long long> key{static_cast<long long>(std::floor(mid.x / kTile)),
                                              static_cast<long long>(std::floor(mid.z / kTile))};
    Tile& tile = tiles[key];
    if (tile.rails.vertices.empty() && tile.ballast.vertices.empty() && tile.far.vertices.empty()) {
        tile.origin = {static_cast<double>(key.first) * kTile, seg.curve.position(0.0).y, static_cast<double>(key.second) * kTile};
    }
    const glm::dvec3 origin = tile.origin;
    if (farOnly) {
        const float top = (seg.gauge > 1.2 ? 2.6f : 1.5f) * 0.5f + 0.25f;
        const float bottom = top + 0.55f;
        const ProfilePoint flat[] = {{-bottom, kBallastBottom}, {-top, kBallastTop}, {top, kBallastTop}, {bottom, kBallastBottom}};
        extrude(tile.far, seg, origin, flat);
        return;
    }

    const float railX = static_cast<float>(seg.gauge * 0.5) + kRailHeadWidth * 0.5f;
    const float h = kRailHeadWidth * 0.5f;
    te::render::MeshData& rails = tile.rails;
    for (float side : {-1.f, 1.f}) {
        const float cx = side * railX;
        const ProfilePoint rail[] = {{cx - h, -kRailHeight - 0.02f}, {cx - h, 0.f}, {cx + h, 0.f},
                                     {cx + h, -kRailHeight - 0.02f}};
        extrude(rails, seg, origin, rail);
    }
    te::render::MeshData& ballast = tile.ballast;
    // Sleeper: 1.5 m narrow gauge, 2.6 m standard gauge; ballast shoulder 0.25 m beyond it.
    const float sleeperLength = seg.gauge > 1.2 ? 2.6f : 1.5f;
    const float top = sleeperLength * 0.5f + 0.25f;
    const float bottom = top + 0.55f;
    const ProfilePoint slopeL[] = {{-bottom, kBallastBottom}, {-top, kBallastTop}};
    const ProfilePoint slopeR[] = {{top, kBallastTop}, {bottom, kBallastBottom}};
    extrude(ballast, seg, origin, slopeL);
    extrude(ballast, seg, origin, slopeR);
    // Sleepers centered in each spacing interval, so joints between segments stay even.
    const double len = seg.curve.length();
    const int count = std::max(1, static_cast<int>(std::floor(len / kSleeperSpacing)));
    const double step = len / count;
    te::render::MeshData& bedTop = tile.bed;
    const ProfilePoint bed[] = {{-top, kBallastTop}, {top, kBallastTop}};
    extrude(bedTop, seg, origin, bed, {0.5f / top, static_cast<float>(1.0 / (step * kBedSleepersPerRepeat))});
    const ProfilePoint flat[] = {{-bottom, kBallastBottom}, {-top, kBallastTop}, {top, kBallastTop}, {bottom, kBallastBottom}};
    extrude(tile.far, seg, origin, flat);


    for (int i = 0; i < count; ++i) {
        const double s = (i + 0.5) * step;
        const glm::dvec3 t = seg.curve.tangent(s);
        te::render::Instance inst;
        const double cant = te::rail::cantAt(seg, s);
        inst.position = seg.curve.position(s) +
                        glm::dvec3(0.0, -kRailHeight - 0.02 - kSleeperThickness * 0.5 + std::abs(cant) * 0.5, 0.0);
        inst.rotation = glm::angleAxis(static_cast<float>(std::atan2(t.x, t.z)), glm::vec3(0.f, 1.f, 0.f));
        if (cant != 0.0) inst.rotation = inst.rotation * glm::angleAxis(static_cast<float>(-te::rail::rollAt(seg, s)), glm::vec3(0.f, 0.f, 1.f));
        inst.scale = {sleeperLength, kSleeperThickness, kSleeperWidth};
        inst.color = rgba(235, 235, 235);
        sleepers.push_back(inst);
    }
}

TrackChunkBuild TrackVisuals::buildChunk(const te::rail::TrackNetwork& track, std::span<const te::u32> segments, bool farOnly) const {
    TrackChunkBuild out;
    for (const te::u32 id : segments) {
        if (id < track.segments().size()) addSegment(out, track, static_cast<te::rail::SegmentId>(id), farOnly);
    }
    return out;
}

void TrackVisuals::uploadChunk(te::render::Renderer& renderer, TrackChunkBuild& build, std::vector<te::render::MeshHandle>& meshes,
                               std::vector<te::render::InstanceSetHandle>& sets, TrackVisualStats* statsOut) const {
    TrackVisualStats local;
    TrackVisualStats& stats = statsOut ? *statsOut : local;
    const auto& tiles = build.tiles;
    const auto& sleepers = build.sleepers;
    const te::render::MeshHandle sleeperMesh = m_sleeperMesh;
    for (const auto& [key, tile] : tiles) {
        stats.vertices += static_cast<u32>(tile.rails.vertices.size() + tile.ballast.vertices.size() + tile.bed.vertices.size());
        const std::string name = "track" + std::to_string(key.first) + "_" + std::to_string(key.second);
        const te::render::Instance railInst = at(tile.origin, rgba(215, 210, 205));
        const te::render::Instance ballastInst = at(tile.origin, rgba(235, 228, 215));
        struct Part {
            const te::render::MeshData* mesh;
            te::render::MaterialHandle material;
            const te::render::Instance* instance;
        };
        const te::render::Instance farInst = at(tile.origin, rgba(128, 118, 104));
        const Part parts[] = {{&tile.rails, m_rail, &railInst}, {&tile.ballast, m_ballast, &ballastInst}, {&tile.bed, m_bed, &ballastInst},
                              {&tile.far, m_far, &farInst}};
        for (const Part& part : parts) {
            if (part.mesh->indices.empty()) continue;
            const auto handle = renderer.createMesh(*part.mesh, name, part.material);
            meshes.push_back(handle);
            sets.push_back(renderer.createInstanceSet(handle, {part.instance, 1}, 1024, kTile, 1.0));
            // LOD: the full track up to kTrackLodDistance, then one flat strip in a single colour per tile
            if (part.mesh == &tile.far) renderer.setInstanceSetCellRange(sets.back(), kTrackLodDistance, 0.0);
            else renderer.setInstanceSetCellRange(sets.back(), 0.0, kTrackLodDistance);
            ++stats.meshes;
        }
    }
    if (!sleepers.empty()) {
        sets.push_back(renderer.createInstanceSet(sleeperMesh, sleepers, 1024, 64.0, kSleeperDistanceScale));
        renderer.setInstanceSetCellRange(sets.back(), 0.0, kTrackLodDistance);
    }
    stats.sleepers += static_cast<u32>(sleepers.size());
}

void TrackVisuals::rebuild(te::render::Renderer& renderer, const te::rail::TrackNetwork& track,
                           const std::filesystem::path& assetsDir) {
    clear(renderer);
    prepare(renderer, assetsDir);
    TrackChunkBuild build;
    for (te::rail::SegmentId id = 0; id < track.segments().size(); ++id) addSegment(build, track, id, false);
    m_stats = {};
    uploadChunk(renderer, build, m_meshes, m_sets, &m_stats);
}

} // namespace game
