#pragma once

// Platforms as textured PSX meshes (assets/pack/<pack>/texture/platform_*): tiled top, tactile strip along the
// edges that face a track, concrete sides. Pieces that meet end to end form one continuous ribbon with
// mitred joints; all platforms merge into one mesh per texture.

#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"
#include "te/world/platform.hpp"

#include <filesystem>
#include <span>
#include <vector>

namespace game {

class PlatformVisuals {
public:
    void rebuild(te::render::Renderer& renderer, std::span<const te::world::PlatformPiece> platforms,
                 const te::rail::TrackNetwork& track, const std::filesystem::path& assetsDir);
    void clear(te::render::Renderer& renderer);

private:
    bool m_shared = false;
    te::render::MaterialHandle m_top;
    te::render::MaterialHandle m_edge;
    te::render::MaterialHandle m_side;
    std::vector<te::render::MeshHandle> m_meshes;
    std::vector<te::render::InstanceSetHandle> m_sets;
};

} // namespace game
