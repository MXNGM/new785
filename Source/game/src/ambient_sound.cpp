#include "ambient_sound.hpp"

#include "asset_packs.hpp"

#include "te/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

namespace game {

void AmbientSound::load(te::audio::AudioEngine& audio, const std::filesystem::path& assetsDir) {
    if (!audio.ok()) return;
    for (const std::filesystem::path& dir : assetTypeDirs(assetsDir, "ambient")) {
        std::ifstream in(dir / "ambient.txt");
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            std::string kind, file;
            float volume = 1.f;
            ss >> kind >> volume >> file;
            if ((kind != "forest" && kind != "open") || file.empty()) continue;
            auto id = audio.load(dir / file, true);
            if (!id) {
                TE_LOG_WARN("audio", "{}", id.error().message);
                continue;
            }
            audio.setSpatial(id.value(), false);
            audio.setMuffled(id.value(), true);
            m_loops.push_back({id.value(), volume, kind == "forest"});
        }
    }
    TE_LOG_INFO("audio", "{} ambient loops", m_loops.size());
}

void AmbientSound::stop(te::audio::AudioEngine& audio) {
    for (const Loop& l : m_loops) {
        if (audio.playing(l.id)) audio.stop(l.id);
    }
}

void AmbientSound::setTrees(std::span<const glm::dvec2> trees) {
    m_trees.assign(trees.begin(), trees.end());
    m_countTimer = 0.0;
}

void AmbientSound::update(te::audio::AudioEngine& audio, const glm::dvec2& listener, bool inCab, double dt) {
    if (m_loops.empty()) return;
    m_countTimer -= dt;
    if (m_countTimer <= 0.0) {
        m_countTimer = 0.5;
        constexpr double kRadius = 60.0;
        int near = 0;
        for (const glm::dvec2& t : m_trees) {
            const glm::dvec2 d = t - listener;
            if (d.x * d.x + d.y * d.y < kRadius * kRadius) ++near;
        }
        m_forestTarget = std::clamp(static_cast<float>(near) / 40.f, 0.f, 1.f); // ASSUMPTION: 40 trees in 60 m = forest
    }
    const float k = 1.f - std::exp(-static_cast<float>(dt) * 0.8f);
    m_forest += (m_forestTarget - m_forest) * k;
    m_cab += ((inCab ? 1.f : 0.f) - m_cab) * (1.f - std::exp(-static_cast<float>(dt) * 4.f));
    const float muffle = 1.f - 0.7f * m_cab;
    for (const Loop& l : m_loops) {
        const float mix = l.forest ? m_forest : 1.f - 0.6f * m_forest;
        const float v = l.volume * mix * muffle;
        audio.setVolume(l.id, v * m_gain);
        if (v > 0.01f && !audio.playing(l.id)) audio.play(l.id);
        else if (v <= 0.01f && audio.playing(l.id)) audio.stop(l.id);
    }
}

} // namespace game
