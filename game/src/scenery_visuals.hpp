#pragma once

// Static station scenery (M5) as GPU objects: grass, roads and buildings merged into meshes per
// 256 m chunk (float vertices relative to the chunk origin), instanced trees, connector strips.
// Ground level is y = 0 (rail head of generated stations at 0.45).

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"
#include "te/world/connector.hpp"
#include "te/world/scenery.hpp"

#include <array>
#include <filesystem>
#include <span>
#include <vector>

namespace game {

struct SceneryVisualStats {
    te::u32 meshes = 0;
    te::u32 trees = 0;
    te::u32 triangles = 0;
};

class SceneryVisuals {
public:
    void rebuild(te::render::Renderer& renderer, const te::world::Scenery& scenery, const te::rail::TrackNetwork& track,
                 std::span<const te::world::Connector> connectors, const std::filesystem::path& assetsDir);
    void clear(te::render::Renderer& renderer);
    [[nodiscard]] const SceneryVisualStats& stats() const noexcept { return m_stats; }

private:
    void createShared(te::render::Renderer& renderer, const std::filesystem::path& assetsDir);

    bool m_shared = false;
    te::render::MaterialHandle m_grass;
    te::render::MaterialHandle m_palette;
    te::render::MaterialHandle m_facades;
    te::render::MaterialHandle m_roofs;
    std::array<te::render::MeshHandle, te::world::kTreeVariants> m_treeMeshes{};
    std::vector<te::render::MeshHandle> m_meshes;
    std::vector<te::render::InstanceSetHandle> m_sets;
    SceneryVisualStats m_stats;
};

} // namespace game
