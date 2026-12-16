#pragma once

// Nature ambience from pack/<pack>/ambient/ambient.txt: loops crossfaded by the surroundings
// (forest = trees near the listener, open = station / fields), quieter inside the cab.
//   forest | open <volume> <file>

#include "te/audio/audio.hpp"

#include <glm/vec2.hpp>

#include <filesystem>
#include <span>
#include <vector>

namespace game {

class AmbientSound {
public:
    void load(te::audio::AudioEngine& audio, const std::filesystem::path& assetsDir);
    void stop(te::audio::AudioEngine& audio); // all loops off (launcher)
    void setTrees(std::span<const glm::dvec2> trees);
    void update(te::audio::AudioEngine& audio, const glm::dvec2& listener, bool inCab, double dt);
    void setGain(float gain) noexcept { m_gain = gain; }

private:
    struct Loop {
        te::audio::SoundId id = te::audio::kNoSound;
        float volume = 1.f;
        bool forest = false;
    };
    std::vector<Loop> m_loops;
    std::vector<glm::dvec2> m_trees;
    double m_countTimer = 0.0;
    float m_forestTarget = 0.f, m_forest = 0.f, m_cab = 0.f;
    float m_gain = 1.f;
};

} // namespace game
