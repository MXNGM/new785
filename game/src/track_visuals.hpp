#pragma once

// Turns a track network into renderable geometry: extruded rails and ballast per
// segment (float vertices relative to the segment start, so far tiles stay precise)
// and instanced sleepers. Centerline height = top of rail.

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"

#include <filesystem>
#include <vector>

namespace game {

struct TrackVisualStats {
    te::u32 meshes = 0;
    te::u32 sleepers = 0;
    te::u32 vertices = 0;
};

// Owns the GPU objects of the track; rebuild() replaces them all (incremental per-segment
// updates come when maps get big).
class TrackVisuals {
public:
    void rebuild(te::render::Renderer& renderer, const te::rail::TrackNetwork& track, const std::filesystem::path& assetsDir);
    void clear(te::render::Renderer& renderer);
    [[nodiscard]] const TrackVisualStats& stats() const noexcept { return m_stats; }

private:
    bool m_shared = false;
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
