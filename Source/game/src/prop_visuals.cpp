#include "prop_visuals.hpp"

#include "asset_packs.hpp"

#include "te/core/log.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>

namespace game {

std::vector<std::string> listPropModels(const std::filesystem::path& assetsDir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const std::filesystem::path& dir : assetTypeDirs(assetsDir, "prop")) {
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string name = e.path().filename().string();
            if (e.is_directory(ec) && std::filesystem::exists(e.path() / (name + ".glb"), ec)) out.push_back(name);
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

void PropVisuals::clear(te::render::Renderer& renderer) {
    for (auto set : m_sets) renderer.destroyInstanceSet(set);
    m_sets.clear();
}

void PropVisuals::rebuild(te::render::Renderer& renderer, std::span<const te::world::Prop> props,
                          const std::filesystem::path& assetsDir, double distanceScale) {
    clear(renderer);
    std::map<std::string, std::vector<te::render::Instance>> byModel;
    for (const te::world::Prop& p : props) {
        te::render::Instance inst;
        inst.position = {p.x, 0.0, p.z};
        inst.rotation = glm::angleAxis(static_cast<float>(p.yaw), glm::vec3(0.f, 1.f, 0.f));
        byModel[p.model].push_back(inst);
    }
    for (const auto& [name, instances] : byModel) {
        auto it = m_models.find(name);
        if (it == m_models.end()) {
            const auto rel = std::filesystem::path(name) / (name + ".glb");
            auto path = findAsset(assetsDir, "prop", rel);
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) path = findAsset(assetsDir, "model", rel);
            auto model = renderer.loadModel(path);
            if (!model) TE_LOG_WARN("app", "prop {}: {}", name, model.error().message);
            it = m_models.emplace(name, model ? std::move(model).value() : te::render::Model{}).first;
        }
        for (te::render::MeshHandle part : it->second.parts) m_sets.push_back(renderer.createInstanceSet(part, instances, 256, 64.0, distanceScale));
    }
}

} // namespace game
