#pragma once

// Sounds of the driven loco from model/sounds.txt (written by the E3D import):
//   engine <rpm> <file>          engine samples, crossfaded by rpm, pitch = rpm / <rpm>
//   engine_stop <file>           played once when the engine stops
//   turbo | motor | running | oilpump <file>   loops driven by load, speed
//   brake <km/h> <file>          brake squeal by speed
//   horn <start|-> <loop> <stop|->
//   tick <file>                  speed recorder (Hasler) tick, each needle refresh
//   tacho <km/h> <file>          speed recorder clockwork loop by speed

#include "te/audio/audio.hpp"

#include <glm/vec3.hpp>

#include <filesystem>
#include <utility>
#include <vector>

namespace game {

struct LocoSoundState {
    double rpm = 0.0;
    double idleRpm = 400.0;
    double maxRpm = 1000.0;
    bool engine = false;   // the loco has a diesel engine (else only running noise, brakes, horn)
    bool running = false;
    bool oilPump = false;
    double load = 0.0;     // 0..1
    double speed = 0.0;    // m/s, absolute
    double brake = 0.0;    // brake cylinder 0..1
    bool horn = false;
    float speedKmh = 0.f;   // as shown by the speed recorder
    bool haslerTick = false;
    glm::vec3 cabOffset{0.f, 0.f, 1000.f}; // driver's seat minus listener [m]
};

class LocoSound {
public:
    // Loads modelDir/sounds.txt (replaces the previous loco's sounds). Missing file = silence.
    void load(te::audio::AudioEngine& audio, const std::filesystem::path& modelDir);
    void clear(te::audio::AudioEngine& audio);
    // `offset` = loco position minus listener position, world axes [m].
    void update(te::audio::AudioEngine& audio, const LocoSoundState& s, const glm::vec3& offset);
    [[nodiscard]] const std::filesystem::path& modelDir() const noexcept { return m_dir; }

private:
    using Id = te::audio::SoundId;
    static constexpr Id kNone = te::audio::kNoSound;
    void loop(te::audio::AudioEngine& audio, Id id, float volume, float pitch, const glm::vec3& at);

    std::filesystem::path m_dir;
    std::vector<std::pair<double, Id>> m_engine; // rpm, sound (sorted)
    std::vector<std::pair<double, Id>> m_brake;  // km/h, sound (sorted)
    std::vector<std::pair<double, Id>> m_tacho;  // km/h, sound (sorted)
    Id m_tick = kNone;
    std::vector<Id> m_all;
    Id m_engineStop = kNone, m_turbo = kNone, m_motor = kNone, m_running = kNone, m_oilPump = kNone;
    Id m_hornStart = kNone, m_hornLoop = kNone, m_hornStop = kNone;
    bool m_wasRunning = false;
    bool m_hornOn = false;
};

} // namespace game
