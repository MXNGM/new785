#include "platform_visuals.hpp"

#include "demo_track.hpp"
#include "scenery_textures.hpp"

#include <array>
#include <cmath>

namespace game {
namespace {
using te::u32;
using te::render::MeshData;

constexpr double kEdgeStrip = 0.5;        // tactile strip width [m]
constexpr double kEdgeTrackSearch = 2.6;  // a track axis this close to the edge gets a strip [m]
constexpr float kUvPerMeter = 0.5f;       // platform textures repeat every 2 m

// Quad a-b-c-d (counter-clockwise seen from the normal side) with its own UVs.
void addQuad(MeshData& m, const std::array<glm::vec3, 4>& p, const std::array<glm::vec2, 4>& uv, glm::vec3 n) {
    const auto base = static_cast<u32>(m.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) m.vertices.push_back({p[i], n, uv[i]});
    if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), n) >= 0.f) {
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    } else {
        m.indices.insert(m.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }
}

bool edgeFacesTrack(const te::rail::TrackNetwork& track, const glm::dvec2& a, const glm::dvec2& b) {
    for (const double t : {0.1, 0.5, 0.9}) {
        const glm::dvec2 p = a + (b - a) * t;
        if (track.nearest({p.x, 0.0, p.y}, kEdgeTrackSearch)) return true;
    }
    return false;
}

} // namespace

void PlatformVisuals::clear(te::render::Renderer& renderer) {
    for (auto set : m_sets) renderer.destroyInstanceSet(set);
    for (auto mesh : m_meshes) renderer.destroyMesh(mesh);
    m_sets.clear();
    m_meshes.clear();
}

void PlatformVisuals::rebuild(te::render::Renderer& renderer, std::span<const te::world::PlatformPiece> platforms,
                              const te::rail::TrackNetwork& track, const std::filesystem::path& assetsDir) {
    clear(renderer);
    if (platforms.empty()) return;
    if (!m_shared) {
        m_shared = true;
        m_top = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "platforms/top.dds", 120, 120, 118)});
        m_edge = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "platforms/edge.dds", 200, 190, 40)});
        m_side = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "platforms/side.dds", 175, 172, 165)});
    }
    const glm::dvec3 origin{platforms[0].x0, 0.0, platforms[0].z0};
    auto rel = [&](const glm::dvec2& p, double y) {
        return glm::vec3(static_cast<float>(p.x - origin.x), static_cast<float>(y), static_cast<float>(p.y - origin.z));
    };
    MeshData top, edge, side;
    const glm::vec3 up(0.f, 1.f, 0.f);
    for (const te::world::PlatformPiece& p : platforms) {
        const double len = p.length();
        if (len < 1e-3) continue;
        const glm::dvec2 a(p.x0, p.z0);
        const glm::dvec2 dir = (glm::dvec2(p.x1, p.z1) - a) / len;
        const glm::dvec2 left(-dir.y, dir.x);
        const double half = p.width * 0.5;
        const double height = kTrackHeight + p.height;
        const auto l = static_cast<float>(len) * kUvPerMeter;
        // Across the platform: [-half, half] along `left`; strips cut into the top where a track runs.
        const bool stripLeft = edgeFacesTrack(track, a + left * half, a + dir * len + left * half);
        const bool stripRight = edgeFacesTrack(track, a - left * half, a + dir * len - left * half);
        const double strip = std::min(kEdgeStrip, p.width * 0.25);
        const double inL = stripLeft ? half - strip : half;
        const double inR = stripRight ? -half + strip : -half;
        auto corner = [&](double along, double across) { return a + dir * along + left * across; };
        auto band = [&](MeshData& m, double from, double to) {
            const auto u0 = static_cast<float>(from) * kUvPerMeter;
            const auto u1 = static_cast<float>(to) * kUvPerMeter;
            addQuad(m, {rel(corner(0.0, from), height), rel(corner(0.0, to), height), rel(corner(len, to), height),
                        rel(corner(len, from), height)},
                    {glm::vec2(u0, 0.f), glm::vec2(u1, 0.f), glm::vec2(u1, l), glm::vec2(u0, l)}, up);
        };
        band(top, inR, inL);
        if (stripLeft) band(edge, inL, half);
        if (stripRight) band(edge, -half, inR);

        const std::array<glm::dvec2, 4> ring{corner(0.0, -half), corner(len, -half), corner(len, half), corner(0.0, half)};
        for (std::size_t i = 0; i < 4; ++i) {
            const glm::dvec2 s0 = ring[i];
            const glm::dvec2 s1 = ring[(i + 1) % 4];
            const glm::dvec2 e = s1 - s0;
            const glm::vec3 n(static_cast<float>(e.y), 0.f, static_cast<float>(-e.x));
            const auto u = static_cast<float>(glm::length(e)) * kUvPerMeter;
            const auto v = static_cast<float>(height) * kUvPerMeter;
            addQuad(side, {rel(s0, 0.0), rel(s1, 0.0), rel(s1, height), rel(s0, height)},
                    {glm::vec2(0.f, v), glm::vec2(u, v), glm::vec2(u, 0.f), glm::vec2(0.f, 0.f)}, glm::normalize(n));
        }
    }
    auto upload = [&](const MeshData& mesh, te::render::MaterialHandle material, const char* name) {
        if (mesh.indices.empty()) return;
        const te::render::MeshHandle h = renderer.createMesh(mesh, name, material);
        te::render::Instance inst;
        inst.position = origin;
        m_meshes.push_back(h);
        m_sets.push_back(renderer.createInstanceSet(h, {&inst, 1}));
    };
    upload(top, m_top, "platform_top");
    upload(edge, m_edge, "platform_edge");
    upload(side, m_side, "platform_side");
}

} // namespace game
