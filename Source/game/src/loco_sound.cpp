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

void LocoSound::load(te::audio::AudioEngine& audio, const std::filesystem::path& modelDir, const std::filesystem::path& enginePack,
                     const std::filesystem::path& generatorPack, const std::filesystem::path& motorPack) {
    clear(audio);
    m_dir = modelDir;
    m_pack = enginePack;
    m_genPack = generatorPack;
    m_motorPack = motorPack;
    std::ifstream file(modelDir / "sounds.txt");
    if (!file || !audio.ok()) return;
    std::string text;
    {
        const auto isEngineKind = [](const std::string& kind) { return kind == "engine" || kind == "engine_stop" || kind == "turbo"; };
        const auto isGeneratorKind = [](const std::string& kind) { return kind == "generator"; };
        std::string motorLine;
        if (!motorPack.empty()) {
            std::ifstream mp(motorPack / "sounds.txt");
            for (std::string line; std::getline(mp, line);) {
                std::istringstream ss(line);
                std::string kind, f;
                ss >> kind >> f;
                if (kind == "motor" && !f.empty()) motorLine = "motor " + (motorPack / "sounds" / f).generic_string() + '\n';
            }
        }
        std::ifstream pack;
        if (!enginePack.empty()) pack.open(enginePack / "sounds.txt");
        const bool usePack = pack.is_open();
        for (std::string line; std::getline(file, line);) {
            std::istringstream ss(line);
            std::string kind;
            ss >> kind;
            if (usePack && isEngineKind(kind)) continue;
            if (!motorLine.empty() && kind == "motor") continue;
            text += line + '\n';
        }
        std::ifstream genPack;
        if (!generatorPack.empty()) genPack.open(generatorPack / "sounds.txt");
        if (genPack.is_open()) {
            for (std::string line; std::getline(genPack, line);) {
                std::istringstream ss(line);
                std::string kind, f;
                ss >> kind >> f;
                if (isGeneratorKind(kind) && !f.empty()) text += "generator " + (generatorPack / "sounds" / f).generic_string() + '\n';
            }
        }
        text += motorLine;
        if (usePack) {
            for (std::string line; std::getline(pack, line);) {
                std::istringstream ss(line);
                std::vector<std::string> tok;
                for (std::string t; ss >> t;) tok.push_back(t);
                if (tok.empty() || !isEngineKind(tok[0])) continue;
                const std::size_t at = tok[0] == "engine" ? 2 : 1;
                if (tok.size() <= at) continue;
                if (tok[at] != "-") tok[at] = (enginePack / "sounds" / tok[at]).generic_string();
                for (const std::string& t : tok) text += t + ' ';
                text += '\n';
            }
        }
    }
    std::istringstream in(text);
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
        } else if (kind == "squeal" && !b.empty()) {
            m_squeal.emplace_back(std::atof(a.c_str()), get(b, true));
        } else if (kind == "ctl" && !b.empty()) {
            const int k = std::atoi(a.c_str());
            if (k > 0 && k < te::assets::kCtlCount) {
                m_ctl[static_cast<std::size_t>(k)].inc = get(b, false);
                m_ctl[static_cast<std::size_t>(k)].dec = get(c, false);
            }
        } else if (kind == "ctlpos" && !c.empty()) {
            const int k = std::atoi(a.c_str());
            if (k > 0 && k < te::assets::kCtlCount) {
                if (const Id id = get(c, false); id != kNone) m_ctl[static_cast<std::size_t>(k)].positions.emplace_back(std::atoi(b.c_str()), id);
            }
        } else if (kind == "emergency") {
            m_emBegin = get(a, false);
            m_emLoop = get(b, true);
            m_emEnd = get(c, false);
        } else if (kind == "tick") {
            m_tick = get(a, false);
        } else if (kind == "engine_stop") {
            m_engineStop = get(a, false);
        } else if (kind == "turbo") {
            m_turbo = get(a, true);
        } else if (kind == "generator") {
            m_generator = get(a, true);
        } else if (kind == "motor") {
            m_motor = get(a, true);
        } else if (kind == "running") {
            m_running = get(a, true);
        } else if (kind == "oilpump") {
            m_oilPump = get(a, true);
        } else if (kind == "fuelpump") {
            m_fuelPump = get(a, true);
        } else if (kind == "compressor") {
            m_compressor = get(a, true);
        } else if (kind == "sand") {
            m_sand = get(a, true);
        } else if (kind == "releaser") {
            m_releaser = get(a, true);
        } else if (kind == "unbrake") {
            m_unbrake = get(a, true);
        } else if (kind == "air") {
            m_air = get(a, true);
        } else if (kind == "air_fill") {
            m_airFill = get(a, true);
        } else if (kind == "air_emergency") {
            m_airEmergency = get(a, true);
        } else if (kind == "coupler_attach") {
            m_couplerOn = get(a, false);
        } else if (kind == "coupler_detach") {
            m_couplerOff = get(a, false);
        } else if (kind == "hose_attach") {
            m_hoseOn = get(a, false);
        } else if (kind == "hose_detach") {
            m_hoseOff = get(a, false);
        } else if (kind == "horn" || kind == "horn_high") {
            Horn& h = m_horns[kind == "horn" ? 0 : 1];
            h.start = get(a, false);
            h.loop = get(b, true);
            h.stop = get(c, false);
        }
    }
    std::sort(m_engine.begin(), m_engine.end());
    std::sort(m_brake.begin(), m_brake.end());
    std::sort(m_tacho.begin(), m_tacho.end());
    for (const Id id : m_all) audio.setMuffled(id, true);
    for (const Id id : {m_air, m_airFill, m_airEmergency, m_tick}) audio.setMuffled(id, false);
    for (const auto& [v, id] : m_tacho) audio.setMuffled(id, false);
    for (const Control& c : m_ctl) {
        audio.setMuffled(c.inc, false);
        audio.setMuffled(c.dec, false);
        for (const auto& [p, id] : c.positions) audio.setMuffled(id, false);
    }
    std::sort(m_squeal.begin(), m_squeal.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    TE_LOG_INFO("audio", "{}: {} sounds", (modelDir / "sounds.txt").string(), m_all.size());
}

void LocoSound::loop(te::audio::AudioEngine& audio, Id id, float volume, float pitch, const glm::vec3& at, bool fade) {
    if (id == kNone) return;
    if (fade) {
        auto it = std::find_if(m_level.begin(), m_level.end(), [&](const auto& l) { return l.first == id; });
        if (it == m_level.end()) it = m_level.insert(m_level.end(), {id, 0.f});
        const float step = m_dt * 2.f; // ASSUMPTION: full fade in or out in 0.5 s
        it->second += std::clamp(volume - it->second, -step, step);
        volume = it->second;
    }
    if (volume <= 0.003f) {
        if (audio.playing(id)) audio.stop(id);
        return;
    }
    audio.setVolume(id, volume * m_gain);
    audio.setPitch(id, std::clamp(pitch, 0.25f, 4.f));
    audio.setPosition(id, at);
    if (!audio.playing(id)) audio.play(id);
}

void LocoSound::once(te::audio::AudioEngine& audio, Id id, float volume, const glm::vec3& at) {
    if (id == kNone) return;
    audio.stop(id);
    audio.setVolume(id, volume * m_gain);
    audio.setPitch(id, 1.f);
    audio.setPosition(id, at);
    audio.play(id);
}

void LocoSound::horn(te::audio::AudioEngine& audio, Horn& h, bool held, float volume, const glm::vec3& at) {
    if (held && !h.on) {
        if (h.stop != kNone) audio.stop(h.stop);
        once(audio, h.start, volume, at);
    }
    const bool starting = held && h.start != kNone && audio.playing(h.start);
    if (held && !starting) loop(audio, h.loop, volume, 1.f, at, false);
    if (!held && h.on) {
        if (h.start != kNone) audio.stop(h.start);
        if (h.loop != kNone) audio.stop(h.loop);
        once(audio, h.stop, volume, at);
    }
    h.on = held;
}

void LocoSound::coupling(te::audio::AudioEngine& audio, bool coupler, bool attach, const glm::vec3& at) {
    once(audio, coupler ? (attach ? m_couplerOn : m_couplerOff) : (attach ? m_hoseOn : m_hoseOff), 0.5f, at);
}

void LocoSound::controlSounds(te::audio::AudioEngine& audio, const std::array<float, te::assets::kCtlCount>& c, const glm::vec3& at) {
    for (std::size_t i = 0; i < c.size(); ++i) {
        const Control& k = m_ctl[i];
        const float scale = i == te::assets::kCtlIndependent ? 10.f : 1.f;
        const int step = static_cast<int>(std::lround(c[i] * scale));
        const int was = m_ctlStep[i];
        m_ctlStep[i] = step;
        if (i == te::assets::kCtlHorn || !m_ctlSeen || step == was || (k.inc == kNone && k.dec == kNone && k.positions.empty())) continue;
        Id id = kNone;
        for (const auto& [p, s] : k.positions) {
            if (p == step) id = s;
        }
        if (id == kNone) id = step > was ? k.inc : k.dec;
        if (id == kNone) id = step > was ? k.dec : k.inc;
        const bool lever = i == te::assets::kCtlThrottle || i == te::assets::kCtlBrakeValve || i == te::assets::kCtlIndependent ||
                           i == te::assets::kCtlReverser;
        once(audio, id, lever ? 0.12f : 0.15f, at); // ASSUMPTION: owner: switches were far too loud
    }
    m_ctlSeen = true;
}

void LocoSound::update(te::audio::AudioEngine& audio, const LocoSoundState& s, const glm::vec3& at) {
    if (m_all.empty()) return;
    const auto f = [](double v) { return static_cast<float>(v); };
    m_dt = f(std::min(s.dt, 0.1));
    m_cab += ((s.inCab ? 1.f : 0.f) - m_cab) * (1.f - std::exp(-m_dt * 4.f));
    // ASSUMPTION: cab walls ~30% for low sounds, a 1st-order low-pass at 2.5 kHz takes highs down to ~15-20%
    const float out = 1.f - 0.7f * m_cab;
    audio.setMuffleCutoff(20000.f * std::pow(2500.f / 20000.f, m_cab));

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
        loop(audio, m_engine[i].second, volume * out, f(s.rpm / std::max(1.0, m_engine[i].first)), at);
    }
    if (m_wasRunning && !s.running && m_engineStop != kNone) {
        audio.setPosition(m_engineStop, at);
        audio.play(m_engineStop);
    }
    m_wasRunning = s.running;

    const double rpmFrac = std::clamp((s.rpm - s.idleRpm) / std::max(1.0, s.maxRpm - s.idleRpm), 0.0, 1.0);
    loop(audio, m_turbo, s.running ? out * f(0.15 + 0.85 * rpmFrac * (0.3 + 0.7 * s.load)) : 0.f, f(0.7 + 0.6 * rpmFrac), at);
    loop(audio, m_generator, s.running ? out * f(0.12 + 0.5 * s.load) : 0.f, f(s.rpm / std::max(1.0, s.maxRpm)), at);
    const float oilTarget = s.oilPump && !s.running ? 1.f : 0.f;
    m_oilLevel += std::clamp(oilTarget - m_oilLevel, -f(s.dt) * 2.f, f(s.dt) * 2.f); // ASSUMPTION: spins up/down in 0.5 s
    loop(audio, m_oilPump, 0.3f * m_oilLevel * out, 0.6f + 0.4f * m_oilLevel, at, false);
    loop(audio, m_fuelPump, s.fuelPump ? 0.25f * out : 0.f, 1.f, at);
    loop(audio, m_compressor, s.compressor ? 0.6f * out : 0.f, 1.f, at);
    loop(audio, m_sand, s.sand ? 0.5f * out : 0.f, 1.f, at);
    loop(audio, m_releaser, s.releaser && s.cylinder > 0.1 ? 0.5f : 0.f, 1.f, at);

    if (s.dt > 0.0) {
        const float k = 1.f - std::exp(-f(s.dt) * 6.f);
        if (m_lastPipe >= 0.0) m_pipeRate += (f((s.pipe - m_lastPipe) / s.dt) - m_pipeRate) * k;
        if (m_lastCylinder >= 0.0) m_cylRate += (f((s.cylinder - m_lastCylinder) / s.dt) - m_cylRate) * k;
        m_lastPipe = s.pipe;
        m_lastCylinder = s.cylinder;
    }
    const glm::vec3 valveAt = s.cabOffset.z < 999.f ? s.cabOffset : at;
    // ASSUMPTION: hiss loudness by pipe pressure rate, full at 0.5 bar/s (service), 0.3 bar/s for the cylinders
    loop(audio, m_air, s.emergency ? 0.f : std::clamp(-m_pipeRate / 0.5f, 0.f, 1.f) * 0.35f, 1.f, valveAt);
    loop(audio, m_airFill, std::clamp(m_pipeRate / 0.5f, 0.f, 1.f) * 0.2f, 1.f, valveAt);
    loop(audio, m_airEmergency, s.emergency && s.pipe > 0.2 ? std::clamp(-m_pipeRate / 0.5f, 0.3f, 1.f) * 0.45f : 0.f, 1.f, valveAt);
    loop(audio, m_unbrake, std::clamp(-m_cylRate / 0.3f, 0.f, 1.f) * 0.3f * out, 1.f, at);

    const bool emergency = s.emergency && s.pipe > 0.3;
    if (emergency && !m_emOn) once(audio, m_emBegin, 0.5f * out, at);
    loop(audio, m_emLoop, emergency && !(m_emBegin != kNone && audio.playing(m_emBegin)) ? 0.5f * out : 0.f, 1.f, at);
    if (!emergency && m_emOn) once(audio, m_emEnd, 0.5f * out, at);
    m_emOn = emergency;
    const double move = std::clamp(s.speed / 8.0, 0.0, 1.0);
    loop(audio, m_motor, out * f(move * (0.25 + 0.75 * s.load)), f(0.5 + s.speed / 15.0), at);
    loop(audio, m_running, out * f(std::clamp(s.speed / 15.0, 0.0, 1.0) * 0.7), f(0.8 + s.speed / 40.0), at);

    const double kmh = s.speed * 3.6;
    Id squeal = kNone;
    for (const auto& [v, id] : m_brake) {
        if (kmh >= v) squeal = id;
    }
    const float squealVol = f(std::clamp(s.brake, 0.0, 1.0) * std::clamp(s.speed / 1.5, 0.0, 1.0));
    for (const auto& [v, id] : m_brake) loop(audio, id, id == squeal ? squealVol * out : 0.f, 1.f, at);
    Id hard = kNone;
    for (const auto& [v, id] : m_squeal) {
        if (kmh >= v) hard = id;
    }
    // ASSUMPTION: squeal above half of full brake cylinder pressure (3.8 bar)
    const float hardVol = f(std::clamp((s.cylinder - 1.9) / 1.9, 0.0, 1.0) * std::clamp(s.speed / 1.0, 0.0, 1.0));
    for (const auto& [v, id] : m_squeal) loop(audio, id, id == hard ? 0.6f * hardVol * out : 0.f, 1.f, at);

    const bool high = m_horns[1].loop != kNone;
    horn(audio, m_horns[0], s.horn || (s.hornHigh && !high), 0.7f * (0.4f + 0.6f * out), at);
    horn(audio, m_horns[1], s.hornHigh, 0.7f * (0.4f + 0.6f * out), at);

    if (s.controls) controlSounds(audio, *s.controls, valveAt);
    const float cabNear = std::clamp(1.f - (glm::length(s.cabOffset) - 1.5f) / 4.f, 0.f, 1.f);
    if (s.haslerTick && m_tick != kNone && cabNear > 0.f) {
        audio.setVolume(m_tick, 0.3f * cabNear * m_gain);
        audio.setPosition(m_tick, s.cabOffset);
        audio.play(m_tick);
    }
    Id clock = kNone;
    for (const auto& [v, id] : m_tacho) {
        if (s.speedKmh >= v) clock = id;
    }
    for (const auto& [v, id] : m_tacho) loop(audio, id, id == clock ? 0.2f * cabNear : 0.f, 1.f, s.cabOffset);
}

} // namespace game
