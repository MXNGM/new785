#include "terrain_height.hpp"
#include "platform_visuals.hpp"

#include "demo_track.hpp"
#include "scenery_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace game {
namespace {
using te::u32;
using te::render::MeshData;

constexpr double kEdgeStrip = 0.5;        // tactile strip width [m]
constexpr double kEdgeTrackSearch = 2.6;  // a track axis this close to the edge gets a strip [m]
constexpr float kUvPerMeter = 0.5f;       // platform textures repeat every 2 m
constexpr double kJoinGap = 1.0;          // piece ends closer than this join into one platform [m]
constexpr double kJoinCos = 0.94;         // and turn by less than ~20 degrees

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

class SegmentGrid {
public:
    explicit SegmentGrid(const te::rail::TrackNetwork& track) : m_track(track) {
        const auto& segments = track.segments();
        for (std::size_t i = 0; i < segments.size(); ++i) {
            const auto& cp = segments[i].curve.controlPoints();
            double x0 = cp[0].x, x1 = x0, z0 = cp[0].z, z1 = z0;
            for (const glm::dvec3& p : cp) {
                x0 = std::min(x0, p.x);
                x1 = std::max(x1, p.x);
                z0 = std::min(z0, p.z);
                z1 = std::max(z1, p.z);
            }
            for (long long cx = cell(x0 - kEdgeTrackSearch); cx <= cell(x1 + kEdgeTrackSearch); ++cx)
                for (long long cz = cell(z0 - kEdgeTrackSearch); cz <= cell(z1 + kEdgeTrackSearch); ++cz) m_cells[key(cx, cz)].push_back(i);
        }
    }
    [[nodiscard]] bool near(const glm::dvec2& p) const {
        const auto it = m_cells.find(key(cell(p.x), cell(p.y)));
        if (it == m_cells.end()) return false;
        for (const std::size_t i : it->second) {
            if (te::rail::closestPoint(m_track.segments()[i].curve, {p.x, 0.0, p.y}, kEdgeTrackSearch)) return true;
        }
        return false;
    }

private:
    static constexpr double kCell = 32.0;
    static long long cell(double v) { return static_cast<long long>(std::floor(v / kCell)); }
    static long long key(long long x, long long z) { return (x << 32) ^ static_cast<unsigned>(z); }
    const te::rail::TrackNetwork& m_track;
    std::unordered_map<long long, std::vector<std::size_t>> m_cells;
};

bool edgeFacesTrack(const SegmentGrid& grid, const glm::dvec2& a, const glm::dvec2& b) {
    for (const double t : {0.1, 0.5, 0.9}) {
        if (grid.near(a + (b - a) * t)) return true;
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
        m_top = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "platform_top.dds", 120, 120, 118)});
        m_edge = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "platform_edge.dds", 200, 190, 40)});
        m_side = renderer.createMaterial({.albedo = loadSceneryTexture(renderer, assetsDir, "texture", "platform_side.dds", 175, 172, 165)});
    }
    const glm::dvec3 origin{platforms[0].x0, 0.0, platforms[0].z0};
    auto rel = [&](const glm::dvec2& p, double y) {
        return glm::vec3(static_cast<float>(p.x - origin.x), static_cast<float>(y + terrainY(p.x, p.y)), static_cast<float>(p.y - origin.z));
    };
    MeshData top, edge, side;
    const glm::vec3 up(0.f, 1.f, 0.f);
    // Pieces that meet end to end (and run the same way) form one platform: a continuous ribbon with
    // mitred joints, so pieces never step or gap where they meet.
    const std::size_t n = platforms.size();
    std::vector<int> next(n, -1), prev(n, -1);
    auto cellKey = [](double x, double z) {
        return (static_cast<long long>(std::floor(x / kJoinGap)) << 32) ^ static_cast<unsigned>(static_cast<long long>(std::floor(z / kJoinGap)));
    };
    std::unordered_map<long long, std::vector<std::size_t>> starts;
    for (std::size_t j = 0; j < n; ++j) starts[cellKey(platforms[j].x0, platforms[j].z0)].push_back(j);
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < n; ++i) {
        const auto& pi = platforms[i];
        if (pi.length() < 1e-3) continue;
        const glm::dvec2 di = glm::dvec2(pi.x1 - pi.x0, pi.z1 - pi.z0) / pi.length();
        double best = kJoinGap;
        near.clear();
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                const auto it = starts.find(cellKey(pi.x1 + dx * kJoinGap, pi.z1 + dz * kJoinGap));
                if (it != starts.end()) near.insert(near.end(), it->second.begin(), it->second.end());
            }
        }
        std::sort(near.begin(), near.end());
        for (const std::size_t j : near) {
            const auto& pj = platforms[j];
            if (j == i || prev[j] >= 0 || pj.length() < 1e-3) continue;
            const double d = std::hypot(pj.x0 - pi.x1, pj.z0 - pi.z1);
            const glm::dvec2 dj = glm::dvec2(pj.x1 - pj.x0, pj.z1 - pj.z0) / pj.length();
            if (d < best && glm::dot(di, dj) > kJoinCos) {
                best = d;
                next[i] = static_cast<int>(j);
            }
        }
        if (next[i] >= 0) prev[static_cast<std::size_t>(next[i])] = static_cast<int>(i);
    }
    const SegmentGrid grid(track);
    std::vector<bool> used(n, false);
    for (std::size_t first = 0; first < n; ++first) {
        if (used[first] || platforms[first].length() < 1e-3) continue;
        std::size_t head = first;
        while (prev[head] >= 0 && !used[static_cast<std::size_t>(prev[head])] && static_cast<std::size_t>(prev[head]) != first)
            head = static_cast<std::size_t>(prev[head]);
        std::vector<std::size_t> chain;
        for (int k = static_cast<int>(head); k >= 0 && !used[static_cast<std::size_t>(k)]; k = next[static_cast<std::size_t>(k)]) {
            used[static_cast<std::size_t>(k)] = true;
            chain.push_back(static_cast<std::size_t>(k));
        }
        struct Vertex {
            glm::dvec2 p, left;
            double half, height;
        };
        std::vector<Vertex> vs;
        auto dirOf = [&](std::size_t k) {
            const auto& q = platforms[k];
            return glm::dvec2(q.x1 - q.x0, q.z1 - q.z0) / q.length();
        };
        for (std::size_t k = 0; k <= chain.size(); ++k) {
            const auto* a = k > 0 ? &platforms[chain[k - 1]] : nullptr;
            const auto* b = k < chain.size() ? &platforms[chain[k]] : nullptr;
            glm::dvec2 p, d;
            double half, height;
            if (a && b) {
                p = (glm::dvec2(a->x1, a->z1) + glm::dvec2(b->x0, b->z0)) * 0.5;
                d = glm::normalize(dirOf(chain[k - 1]) + dirOf(chain[k]));
                half = (a->width + b->width) * 0.25;
                height = (a->height + b->height) * 0.5;
            } else if (b) {
                p = {b->x0, b->z0};
                d = dirOf(chain[k]);
                half = b->width * 0.5;
                height = b->height;
            } else {
                p = {a->x1, a->z1};
                d = dirOf(chain[k - 1]);
                half = a->width * 0.5;
                height = a->height;
            }
            vs.push_back({p, glm::dvec2(-d.y, d.x), half, kTrackHeight + height});
        }
        double along = 0.0;
        for (std::size_t k = 0; k < chain.size(); ++k) {
            const Vertex& v0 = vs[k];
            const Vertex& v1 = vs[k + 1];
            const double len = glm::length(v1.p - v0.p);
            const bool stripLeft = edgeFacesTrack(grid, v0.p + v0.left * v0.half, v1.p + v1.left * v1.half);
            const bool stripRight = edgeFacesTrack(grid, v0.p - v0.left * v0.half, v1.p - v1.left * v1.half);
            auto at = [&](const Vertex& v, double across) { return v.p + v.left * across; };
            // across in units of the half width at each end: -1 right edge, 1 left edge
            auto band = [&](MeshData& m, double from0, double to0, double from1, double to1) {
                const auto u0 = static_cast<float>(along) * kUvPerMeter;
                const auto u1 = static_cast<float>(along + len) * kUvPerMeter;
                addQuad(m, {rel(at(v0, from0), v0.height), rel(at(v0, to0), v0.height), rel(at(v1, to1), v1.height),
                            rel(at(v1, from1), v1.height)},
                        {glm::vec2(static_cast<float>(from0) * kUvPerMeter, u0), glm::vec2(static_cast<float>(to0) * kUvPerMeter, u0),
                         glm::vec2(static_cast<float>(to1) * kUvPerMeter, u1), glm::vec2(static_cast<float>(from1) * kUvPerMeter, u1)},
                        up);
            };
            const double s0 = std::min(kEdgeStrip, v0.half * 0.5), s1 = std::min(kEdgeStrip, v1.half * 0.5);
            const double l0 = stripLeft ? v0.half - s0 : v0.half, l1 = stripLeft ? v1.half - s1 : v1.half;
            const double r0 = stripRight ? -v0.half + s0 : -v0.half, r1 = stripRight ? -v1.half + s1 : -v1.half;
            band(top, r0, l0, r1, l1);
            if (stripLeft) band(edge, l0, v0.half, l1, v1.half);
            if (stripRight) band(edge, -v0.half, r0, -v1.half, r1);
            for (const double sgn : {1.0, -1.0}) {
                const glm::dvec2 e0 = at(v0, sgn * v0.half), e1 = at(v1, sgn * v1.half);
                const glm::dvec2 e = sgn > 0 ? e0 - e1 : e1 - e0;
                const glm::vec3 nrm = glm::normalize(glm::vec3(static_cast<float>(e.y), 0.f, static_cast<float>(-e.x)));
                const auto u0 = static_cast<float>(along) * kUvPerMeter, u1 = static_cast<float>(along + len) * kUvPerMeter;
                const auto h0 = static_cast<float>(v0.height) * kUvPerMeter, h1 = static_cast<float>(v1.height) * kUvPerMeter;
                addQuad(side, {rel(e0, 0.0), rel(e1, 0.0), rel(e1, v1.height), rel(e0, v0.height)},
                        {glm::vec2(u0, h0), glm::vec2(u1, h1), glm::vec2(u1, 0.f), glm::vec2(u0, 0.f)}, nrm);
            }
            along += len;
        }
        for (const std::size_t k : {std::size_t{0}, vs.size() - 1}) {
            const Vertex& v = vs[k];
            const glm::dvec2 d(v.left.y, -v.left.x);
            const glm::dvec2 out = k == 0 ? -d : d;
            const glm::dvec2 a = v.p + v.left * v.half, b = v.p - v.left * v.half;
            const auto w = static_cast<float>(v.half * 2.0) * kUvPerMeter, h = static_cast<float>(v.height) * kUvPerMeter;
            addQuad(side, {rel(a, 0.0), rel(b, 0.0), rel(b, v.height), rel(a, v.height)},
                    {glm::vec2(0.f, h), glm::vec2(w, h), glm::vec2(w, 0.f), glm::vec2(0.f, 0.f)},
                    glm::vec3(static_cast<float>(out.x), 0.f, static_cast<float>(out.y)));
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
