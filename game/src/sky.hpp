#pragma once

// Skies: assets/pack/<pack>/sky/sky.txt lists equirectangular skies (<name>.dds next to it) with the sun's
// position read from the picture and the horizon / zenith colours (linear) used for fog and the gradient.

#include "asset_packs.hpp"

#include "te/assets/texture_data.hpp"
#include "te/core/log.hpp"
#include "te/render/renderer.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace game {

struct SkyEntry {
    std::string name;
    std::filesystem::path file;
    float azimuthDeg = 0.f;
    float elevationDeg = 45.f;
    glm::vec3 horizon{0.62f, 0.66f, 0.66f};
    glm::vec3 zenith{0.20f, 0.38f, 0.66f};
};

[[nodiscard]] inline std::vector<SkyEntry> loadSkyList(const std::filesystem::path& assetsDir) {
    std::vector<SkyEntry> out;
    for (const auto& dir : assetTypeDirs(assetsDir, "sky")) {
        std::ifstream in(dir / "sky.txt");
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            SkyEntry e;
            ss >> e.name >> e.azimuthDeg >> e.elevationDeg >> e.horizon.r >> e.horizon.g >> e.horizon.b >> e.zenith.r >> e.zenith.g >> e.zenith.b;
            if (!ss) continue;
            e.file = dir / (e.name + ".dds");
            out.push_back(std::move(e));
        }
    }
    return out;
}

// Towards the sun; the light never goes below 14 degrees so the ground stays lit at sunset.
[[nodiscard]] inline glm::vec3 skySunDirection(const SkyEntry& e, float turnDeg) {
    const float az = glm::radians(e.azimuthDeg + turnDeg);
    const float el = glm::radians(std::max(e.elevationDeg, 14.f));
    return {std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el)};
}

// `cache` keeps the loaded texture so switching back does not upload it again.
inline bool applySky(te::render::Renderer& renderer, const SkyEntry& e, te::rhi::TextureHandle& cache, float turnDeg) {
    if (cache.isNull()) {
        auto tex = te::assets::loadDds(e.file);
        if (!tex) {
            TE_LOG_WARN("app", "sky {}: {}", e.name, tex.error().message);
            return false;
        }
        cache = renderer.createTexture(tex.value(), "sky." + e.name);
    }
    renderer.setSky(cache, e.horizon, e.zenith, turnDeg / 360.f);
    renderer.setSunDirection(skySunDirection(e, turnDeg));
    return true;
}

} // namespace game
