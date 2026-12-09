#pragma once

// Turns a track network into renderable geometry: extruded rails and ballast per
// segment (float vertices relative to the segment start, so far tiles stay precise)
// and instanced sleepers. Centerline height = top of rail.

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"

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
    void rebuild(te::render::Renderer& renderer, const te::rail::TrackNetwork& track);
    void clear(te::render::Renderer& renderer);
    [[nodiscard]] const TrackVisualStats& stats() const noexcept { return m_stats; }

private:
    std::vector<te::render::MeshHandle> m_meshes;
    std::vector<te::render::InstanceSetHandle> m_sets;
    TrackVisualStats m_stats;
};

} // namespace game
