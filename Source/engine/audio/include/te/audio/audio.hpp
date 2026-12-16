#pragma once

// Audio playback (miniaudio). Sounds are decoded into memory when loaded; per-frame calls only set
// parameters (no allocation). Positions are relative to the listener origin given in setListener.

#include "te/core/result.hpp"
#include "te/core/types.hpp"

#include <glm/vec3.hpp>

#include <filesystem>
#include <memory>
#include <vector>

namespace te::audio {

using SoundId = u32;
inline constexpr SoundId kNoSound = ~0u;

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    [[nodiscard]] bool ok() const noexcept;
    // Loads and decodes a file (wav, ogg, mp3, flac). The sound is stopped until play().
    [[nodiscard]] Result<SoundId> load(const std::filesystem::path& path, bool loop);
    void unload(SoundId id);
    void unloadAll();

    void play(SoundId id);           // from the start
    void stop(SoundId id);
    [[nodiscard]] bool playing(SoundId id) const;
    void setVolume(SoundId id, float volume);
    void setPitch(SoundId id, float pitch);
    void setPosition(SoundId id, const glm::vec3& position); // metres, listener space origin
    void setSpatial(SoundId id, bool spatial);                // false: no position, plays at the listener
    void setListener(const glm::vec3& forward, const glm::vec3& up);
    void setMasterVolume(float volume);
    // Muffled sounds go through one shared low-pass filter (cab walls); cutoff in Hz, high = open.
    void setMuffled(SoundId id, bool muffled);
    void setMuffleCutoff(float hz);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace te::audio
