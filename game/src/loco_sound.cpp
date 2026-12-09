#include "loco_sound.hpp"

#include "te/core/log.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

namespace game {

void LocoSound::clear(te::audio::AudioEngine& audio) {
    for (const Id id : m_all) audio.unload(id);
    *this = LocoSound{};
}

void LocoSound::load(te::audio::AudioEngine& audio, const std::filesystem::path& modelDir) {
    clear(audio);
    m_dir = modelDir;
    std::ifstream in(modelDir / "sounds.txt");
    if (!in || !audio.ok()) return;
    auto get = [&](const std::string& file, bool looping) -> Id {
        if (file.empty() || file == "-") return kNone;
        auto id = audio.load(modelDir / "sounds" / file, looping);
        if (!id) {
            TE_LOG_WARN("audio", "{}", id.error().message);
            return kNone;
        }
        m_all.push_back(id.value());
        return id.value();
    };
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string kind, a, b, c;
        ss >> kind >> a >> b >> c;
        if (kind == "engine" && !b.empty()) {
            if (const Id id = get(b, true); id != kNone) m_engine.emplace_back(std::atof(a.c_str()), id);
        } else if (kind == "brake" && !b.empty()) {
            if (const Id id = get(b, true); id != kNone) m_brake.emplace_back(std::atof(a.c_str()), id);
        } else if (kind == "tacho" && !b.empty()) {
            if (const Id id = get(b, true); id != kNone) m_tacho.emplace_back(std::atof(a.c_str()), id);
        } else if (kind == "tick") {
            m_tick = get(a, false);
        } else if (kind == "engine_stop") {
            m_engineStop = get(a, false);
        } else if (kind == "turbo") {
            m_turbo = get(a, true);
        } else if (kind == "motor") {
            m_motor = get(a, true);
        } else if (kind == "running") {
            m_running = get(a, true);
        } else if (kind == "oilpump") {
            m_oilPump = get(a, true);
        } else if (kind == "horn") {
            m_hornStart = get(a, false);
            m_hornLoop = get(b, true);
            m_hornStop = get(c, false);
        }
    }
    std::sort(m_engine.begin(), m_engine.end());
    std::sort(m_brake.begin(), m_brake.end());
    std::sort(m_tacho.begin(), m_tacho.end());
    TE_LOG_INFO("audio", "{}: {} sounds", (modelDir / "sounds.txt").string(), m_all.size());
}

void LocoSound::loop(te::audio::AudioEngine& audio, Id id, float volume, float pitch, const glm::vec3& at) {
    if (id == kNone) return;
    if (volume <= 0.01f) {
        if (audio.playing(id)) audio.stop(id);
        return;
    }
    audio.setVolume(id, volume);
    audio.setPitch(id, std::clamp(pitch, 0.25f, 4.f));
    audio.setPosition(id, at);
    if (!audio.playing(id)) audio.play(id);
}

void LocoSound::update(te::audio::AudioEngine& audio, const LocoSoundState& s, const glm::vec3& at) {
    if (m_all.empty()) return;
    const auto f = [](double v) { return static_cast<float>(v); };

    const bool turning = s.engine && s.rpm > 50.0;
    for (std::size_t i = 0; i < m_engine.size(); ++i) {
        float volume = 0.f;
        if (turning) {
            const double r0 = m_engine[i].first;
            const double lo = i > 0 ? m_engine[i - 1].first : -1e9;
            const double hi = i + 1 < m_engine.size() ? m_engine[i + 1].first : 1e9;
            if (s.rpm >= r0 && s.rpm < hi) volume = hi > 1e8 ? 1.f : f(1.0 - (s.rpm - r0) / (hi - r0));
            else if (s.rpm < r0 && s.rpm >= lo) volume = lo < -1e8 ? 1.f : f((s.rpm - lo) / (r0 - lo));
        }
        loop(audio, m_engine[i].second, volume, f(s.rpm / std::max(1.0, m_engine[i].first)), at);
    }
    if (m_wasRunning && !s.running && m_engineStop != kNone) {
        audio.setPosition(m_engineStop, at);
        audio.play(m_engineStop);
    }
    m_wasRunning = s.running;

    const double rpmFrac = std::clamp((s.rpm - s.idleRpm) / std::max(1.0, s.maxRpm - s.idleRpm), 0.0, 1.0);
    loop(audio, m_turbo, s.running ? f(0.15 + 0.85 * rpmFrac * (0.3 + 0.7 * s.load)) : 0.f, f(0.7 + 0.6 * rpmFrac), at);
    loop(audio, m_oilPump, s.oilPump && !s.running ? 0.5f : 0.f, 1.f, at);
    const double move = std::clamp(s.speed / 8.0, 0.0, 1.0);
    loop(audio, m_motor, f(move * (0.25 + 0.75 * s.load)), f(0.5 + s.speed / 15.0), at);
    loop(audio, m_running, f(std::clamp(s.speed / 15.0, 0.0, 1.0) * 0.7), f(0.8 + s.speed / 40.0), at);

    const double kmh = s.speed * 3.6;
    Id squeal = kNone;
    for (const auto& [v, id] : m_brake) {
        if (kmh >= v) squeal = id;
    }
    const float squealVol = f(std::clamp(s.brake, 0.0, 1.0) * std::clamp(s.speed / 1.5, 0.0, 1.0));
    for (const auto& [v, id] : m_brake) loop(audio, id, id == squeal ? squealVol : 0.f, 1.f, at);

    if (s.horn && !m_hornOn) {
        if (m_hornStop != kNone) audio.stop(m_hornStop);
        if (m_hornStart != kNone) {
            audio.setPosition(m_hornStart, at);
            audio.play(m_hornStart);
        }
    }
    if (s.horn) {
        const bool starting = m_hornStart != kNone && audio.playing(m_hornStart);
        loop(audio, m_hornLoop, starting ? 0.f : 1.f, 1.f, at);
    } else if (m_hornOn) {
        if (m_hornLoop != kNone) audio.stop(m_hornLoop);
        if (m_hornStart != kNone) audio.stop(m_hornStart);
        if (m_hornStop != kNone) {
            audio.setPosition(m_hornStop, at);
            audio.play(m_hornStop);
        }
    }
    m_hornOn = s.horn;

    const float cabNear = std::clamp(1.f - (glm::length(s.cabOffset) - 1.5f) / 4.f, 0.f, 1.f);
    if (s.haslerTick && m_tick != kNone && cabNear > 0.f) {
        audio.setVolume(m_tick, 0.65f * cabNear);
        audio.setPosition(m_tick, s.cabOffset);
        audio.play(m_tick);
    }
    Id clock = kNone;
    for (const auto& [v, id] : m_tacho) {
        if (s.speedKmh >= v) clock = id;
    }
    for (const auto& [v, id] : m_tacho) loop(audio, id, id == clock ? 0.35f * cabNear : 0.f, 1.f, s.cabOffset);
}

} // namespace game
