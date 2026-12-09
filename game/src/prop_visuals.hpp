#pragma once

// Scenery props (bins, barrels, boxes) as instance sets: one model per mods/scenery/props/<name>/<name>.glb,
// loaded on first use; rebuilt when the simulation's prop list changes (editor commands).

#include "te/render/renderer.hpp"
#include "te/world/scenery.hpp"

#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace game {

// Names of the prop models found in assetsDir/mods/scenery/props (sorted).
[[nodiscard]] std::vector<std::string> listPropModels(const std::filesystem::path& assetsDir);

class PropVisuals {
public:
    void rebuild(te::render::Renderer& renderer, std::span<const te::world::Prop> props, const std::filesystem::path& assetsDir,
                 double distanceScale = 0.4);
    void clear(te::render::Renderer& renderer);

private:
    std::map<std::string, te::render::Model> m_models; // empty parts = failed to load (warned once)
    std::vector<te::render::InstanceSetHandle> m_sets;
};

} // namespace game
