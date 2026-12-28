#include "prop_visuals.hpp"

#include "asset_packs.hpp"
#include "terrain_height.hpp"

#include "te/core/log.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <sstream>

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

namespace {

struct PointInfo {
    float refHeight = 0.f, refDiameter = 0.f, minK = 1.f, maxK = 1.f, tileV = 0.f;
    bool scalable = false;
};

std::map<std::string, PointInfo> loadPoints(const std::filesystem::path& assetsDir) {
    std::map<std::string, PointInfo> out;
    for (const char* type : {"model", "prop"}) {
        for (const std::filesystem::path& dir : assetTypeDirs(assetsDir, type)) {
            std::ifstream in(dir / "points.txt");
            for (std::string line; std::getline(in, line);) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream ls(line);
                std::string name, part;
                PointInfo pi;
                if (!(ls >> name >> pi.refHeight >> pi.refDiameter >> part >> pi.minK >> pi.maxK >> pi.tileV)) continue;
                pi.scalable = part != "-" && pi.refHeight > 0.f && pi.refDiameter > 0.f;
                out[name] = pi;
            }
        }
    }
    return out;
}

} // namespace

void PropVisuals::rebuild(te::render::Renderer& renderer, std::span<const te::world::Prop> props,
                          const std::filesystem::path& assetsDir, double distanceScale) {
    clear(renderer);
    struct Variant {
        std::string name;
        te::render::ModelScale scale;
        bool scaled = false;
        std::vector<te::render::Instance> instances;
    };
    std::map<std::string, Variant> byKey;
    std::map<std::string, PointInfo> points;
    bool pointsLoaded = false;
    for (const te::world::Prop& p : props) {
        te::render::Instance inst;
        inst.position = {p.x, p.elevation + terrainY(p.x, p.z), p.z};
        inst.rotation = glm::angleAxis(static_cast<float>(p.yaw), glm::vec3(0.f, 1.f, 0.f));
        std::string key = p.model;
        te::render::ModelScale sc;
        bool scaled = false;
        if (p.height > 0.0 || p.diameter > 0.0) {
            if (!pointsLoaded) {
                points = loadPoints(assetsDir);
                pointsLoaded = true;
            }
            const auto pt = points.find(p.model);
            if (pt != points.end() && pt->second.scalable) {
                const PointInfo& pi = pt->second;
                const float xz = p.diameter > 0.0 ? std::round(std::clamp(static_cast<float>(p.diameter) / pi.refDiameter, 0.5f, 3.f) * 20.f) / 20.f : 1.f;
                const float th = p.height > 0.0 ? std::round(static_cast<float>(p.height)) : 0.f;
                if (xz != 1.f || th > 0.f) {
                    sc = {pi.refHeight, th, xz, pi.tileV, pi.minK, pi.maxK};
                    scaled = true;
                    key = std::format("{}@{:.0f}@{:.2f}", p.model, th, xz);
                }
            }
        }
        Variant& v = byKey[key];
        v.name = p.model;
        v.scale = sc;
        v.scaled = scaled;
        v.instances.push_back(inst);
    }
    for (const auto& [key, v] : byKey) {
        auto it = m_models.find(key);
        if (it == m_models.end()) {
            const auto rel = std::filesystem::path(v.name) / (v.name + ".glb");
            auto path = findAsset(assetsDir, "prop", rel);
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) path = findAsset(assetsDir, "model", rel);
            auto model = renderer.loadModel(path, v.scaled ? &v.scale : nullptr);
            if (!model) TE_LOG_WARN("app", "prop {}: {}", v.name, model.error().message);
            it = m_models.emplace(key, model ? std::move(model).value() : te::render::Model{}).first;
        }
        for (te::render::MeshHandle part : it->second.parts) m_sets.push_back(renderer.createInstanceSet(part, v.instances, 256, 64.0, distanceScale));
    }
}

} // namespace game
