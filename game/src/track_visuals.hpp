#pragma once

// Turns a track network into renderable geometry: extruded rails and ballast per
// segment (float vertices relative to the segment start, so far tiles stay precise)
// and instanced sleepers. Centerline height = top of rail.

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"

#include <filesystem>
#include <map>
#include <span>
#include <vector>

namespace game {

struct TrackVisualStats {
    te::u32 meshes = 0;
    te::u32 sleepers = 0;
    te::u32 vertices = 0;
};

// Owns the GPU objects of the track; rebuild() replaces them all (incremental per-segment
// updates come when maps get big).
struct TrackChunkBuild {
    struct Tile {
        glm::dvec3 origin{0.0};
        te::render::MeshData rails, ballast, bed, far;
    };
    std::map<std::pair<long long, long long>, Tile> tiles;
    std::vector<te::render::Instance> sleepers;
};

class TrackVisuals {
public:
    void prepare(te::render::Renderer& renderer, const std::filesystem::path& assetsDir);
    [[nodiscard]] TrackChunkBuild buildChunk(const te::rail::TrackNetwork& track, std::span<const te::u32> segments, bool farOnly = false) const;
    void uploadChunk(te::render::Renderer& renderer, TrackChunkBuild& build, std::vector<te::render::MeshHandle>& meshes,
                     std::vector<te::render::InstanceSetHandle>& sets, TrackVisualStats* stats = nullptr) const;
    void rebuild(te::render::Renderer& renderer, const te::rail::TrackNetwork& track, const std::filesystem::path& assetsDir);
    void clear(te::render::Renderer& renderer);
    [[nodiscard]] const TrackVisualStats& stats() const noexcept { return m_stats; }

private:
    void addSegment(TrackChunkBuild& out, const te::rail::TrackNetwork& track, te::rail::SegmentId id, bool farOnly) const;

    bool m_shared = false;
    te::render::MeshHandle m_sleeperMesh;
    te::render::MaterialHandle m_rail;
    te::render::MaterialHandle m_far; // plain colour, far LOD strip
    te::render::MaterialHandle m_ballast;
    te::render::MaterialHandle m_bed;
    te::render::MaterialHandle m_sleeper;
    std::vector<te::render::MeshHandle> m_meshes;
    std::vector<te::render::InstanceSetHandle> m_sets;
    TrackVisualStats m_stats;
};

} // namespace game
