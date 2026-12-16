#include "sound_synth.hpp"

#include "te/dyn/vehicle_def.hpp"
#include "te/dyn/vehicle_io.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

namespace game {

namespace fs = std::filesystem;
using te::dyn::ComponentKind;
using te::dyn::EngineDef;

namespace {

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

struct Noise {
    std::uint32_t s;
    explicit Noise(std::uint32_t seed) : s(seed * 2654435761u + 12345u) {}
    float next() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<std::int32_t>(s)) / 2147483648.f;
    }
};

bool writeWav(const fs::path& path, std::vector<float>& x, float peak) {
    float m = 1e-6f;
    for (const float v : x) m = std::max(m, std::fabs(v));
    const float g = peak / m;
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(x.size() * 2);
    const auto put32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    const auto put16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    out.write("RIFF", 4);
    put32(36 + dataBytes);
    out.write("WAVEfmt ", 8);
    put32(16);
    put16(1);
    put16(1);
    put32(kRate);
    put32(kRate * 2);
    put16(2);
    put16(16);
    out.write("data", 4);
    put32(dataBytes);
    for (const float v : x) {
        const auto s = static_cast<std::int16_t>(std::clamp(v * g, -1.f, 1.f) * 32000.f);
        out.write(reinterpret_cast<const char*>(&s), 2);
    }
    return out.good();
}

struct EngineSpec {
    int cylinders = 8;
    int cycle = 4;
    double idleRpm = 400.0, maxRpm = 1000.0;
    bool turbo = false, roots = false;
};

// One combustion event: a low thump plus a short noise burst, added circularly into a loop buffer.
void addPulse(std::vector<float>& buf, double at, double amp, double thumpHz, Noise& rng, bool wrap) {
    const int n = static_cast<int>(buf.size());
    const int len = static_cast<int>(0.14 * kRate);
    const int start = static_cast<int>(std::round(at * kRate));
    float lp = 0.f;
    for (int i = 0; i < len; ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float thump = static_cast<float>(std::sin(2.0 * kPi * thumpHz * t) * std::exp(-t / 0.035));
        lp += (rng.next() - lp) * 0.35f;
        const float burst = lp * static_cast<float>(std::exp(-t / 0.012));
        int idx = start + i;
        if (wrap) idx %= n;
        else if (idx >= n) break;
        buf[static_cast<std::size_t>(idx)] += static_cast<float>(amp) * (thump * 0.8f + burst * 0.9f);
    }
}

std::vector<float> engineLoop(const EngineSpec& e, double rpm) {
    const double revs = rpm / 60.0;
    const double cycleSeconds = (e.cycle == 4 ? 2.0 : 1.0) / revs;
    const int cycles = std::max(1, static_cast<int>(std::ceil(0.9 / cycleSeconds)));
    const double total = cycleSeconds * cycles;
    const int n = static_cast<int>(std::round(total * kRate));
    std::vector<float> buf(static_cast<std::size_t>(n), 0.f);
    Noise rng(static_cast<std::uint32_t>(e.cylinders * 977 + e.cycle));
    const double thumpHz = 55.0 + 38.0 * std::min(1.0, 2200.0 / std::max(300.0, e.maxRpm * 2.2)) + rpm * 0.02;
    for (int k = 0; k < cycles; ++k) {
        for (int j = 0; j < e.cylinders; ++j) {
            const double jitter = (rng.next() * 0.5) / (e.cylinders * 20.0) * cycleSeconds;
            const double at = k * cycleSeconds + cycleSeconds * j / e.cylinders + jitter;
            addPulse(buf, std::fmod(at, total), 0.85 + 0.15 * rng.next(), thumpHz * (0.97 + 0.06 * (j % 3) / 2.0), rng, true);
        }
    }
    // Mechanical hum at crank frequency and its second harmonic.
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / n * total;
        buf[static_cast<std::size_t>(i)] += static_cast<float>(0.08 * std::sin(2.0 * kPi * revs * 4.0 * t) + 0.05 * std::sin(2.0 * kPi * revs * 8.0 * t));
    }
    return buf;
}

std::vector<float> engineStop(const EngineSpec& e) {
    const double duration = 3.0;
    const int n = static_cast<int>(duration * kRate);
    std::vector<float> buf(static_cast<std::size_t>(n), 0.f);
    Noise rng(static_cast<std::uint32_t>(e.cylinders * 313 + 7));
    double phase = 0.0;
    const double perCycle = e.cylinders;
    double next = 1.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double rpm = e.maxRpm * 0.8 * std::pow(std::max(0.0, 1.0 - t / duration), 2.0);
        phase += rpm / 60.0 / (e.cycle == 4 ? 2.0 : 1.0) / kRate * perCycle;
        if (phase >= next) {
            next += 1.0;
            addPulse(buf, t, 0.8 * std::pow(std::max(0.0, 1.0 - t / duration), 0.7), 55.0 + rpm * 0.03, rng, false);
        }
    }
    return buf;
}

std::vector<float> whine(double baseHz, bool noise, std::uint32_t seed) {
    const int hz = std::max(40, static_cast<int>(std::round(baseHz)));
    const int n = kRate; // one second: integer Hz is periodic
    std::vector<float> buf(static_cast<std::size_t>(n));
    Noise rng(seed);
    float lp = 0.f;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kRate;
        lp += (rng.next() - lp) * 0.2f;
        buf[static_cast<std::size_t>(i)] = static_cast<float>(std::sin(2.0 * kPi * hz * t) * 0.6 + std::sin(2.0 * kPi * hz * 2.0 * t) * 0.25 +
                                                          std::sin(2.0 * kPi * hz * 3.0 * t) * 0.1) + (noise ? lp * 0.12f : 0.f);
    }
    return buf;
}

std::string stamp(const EngineDef& def, ComponentKind kind) {
    std::string s = def.name + '|' + std::to_string(static_cast<int>(kind)) + '|' + def.params;
    for (const auto& [k, v] : def.info) s += '|' + k + '=' + v;
    return s;
}

} // namespace

fs::path generatedSoundPack(const fs::path& enginesDir, const EngineDef& def, ComponentKind kind) {
    std::string safe = def.name;
    for (char& c : safe) {
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    }
    const fs::path dir = enginesDir / "_generated" / ((kind == ComponentKind::Generator ? "gen_" : kind == ComponentKind::TractionMotor ? "tm_" : "eng_") + safe);
    const std::string want = stamp(def, kind);
    std::error_code ec;
    {
        std::ifstream in(dir / "stamp.txt", std::ios::binary);
        const std::string have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (in && have == want && fs::exists(dir / "sounds.txt")) return dir;
    }
    fs::create_directories(dir / "sounds", ec);
    if (ec) return {};
    std::ofstream list(dir / "sounds.txt");
    if (!list) return {};
    list << "# generated from the component design (sound_synth)\n";
    bool ok = true;
    if (kind == ComponentKind::Engine) {
        te::dyn::VehicleDef v = te::dyn::sm42();
        (void)te::dyn::applyVehicleText(v, def.params);
        EngineSpec e;
        e.cylinders = std::clamp(static_cast<int>(std::round(te::dyn::infoNumber(def, "info.cylinders"))), 1, 24);
        if (te::dyn::infoNumber(def, "info.cylinders") < 1.0) e.cylinders = 8;
        e.cycle = te::dyn::infoNumber(def, "info.stroke_cycle") >= 1.0 && te::dyn::infoNumber(def, "info.stroke_cycle") < 3.0 ? 2 : 4;
        e.idleRpm = std::max(100.0, v.diesel.idleRpm);
        e.maxRpm = std::max(e.idleRpm + 50.0, v.diesel.maxRpm);
        std::string asp;
        for (const auto& [k, val] : def.info) {
            if (k == "info.aspiration") asp = val;
        }
        for (char& c : asp) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        e.turbo = asp.find("turbo") != std::string::npos;
        e.roots = asp.find("roots") != std::string::npos;
        const double points[3] = {e.idleRpm, 0.5 * (e.idleRpm + e.maxRpm), e.maxRpm};
        for (const double rpm : points) {
            auto loop = engineLoop(e, rpm);
            const std::string file = "engine_" + std::to_string(static_cast<int>(rpm)) + ".wav";
            ok = writeWav(dir / "sounds" / file, loop, 0.8f) && ok;
            list << "engine " << static_cast<int>(rpm) << ' ' << file << '\n';
        }
        auto stop = engineStop(e);
        ok = writeWav(dir / "sounds" / "engine_stop.wav", stop, 0.8f) && ok;
        list << "engine_stop engine_stop.wav\n";
        if (e.turbo || e.roots) {
            std::vector<float> t = whine(e.turbo ? 2600.0 : 480.0, true, 99);
            if (e.turbo && e.roots) {
                const auto low = whine(480.0, true, 7);
                for (std::size_t i = 0; i < t.size(); ++i) t[i] += low[i] * 0.7f;
            }
            ok = writeWav(dir / "sounds" / "turbo.wav", t, 0.35f) && ok;
            list << "turbo turbo.wav\n";
        }
    } else if (kind == ComponentKind::TractionMotor) {
        const double rated = te::dyn::infoNumber(def, "info.rated_rpm") > 0.0 ? te::dyn::infoNumber(def, "info.rated_rpm") : 500.0;
        auto w = whine(rated / 60.0 * 17.0, true, 57); // gear mesh (17 teeth pinion, as the 17:75 of the SM42) with commutator noise
        ok = writeWav(dir / "sounds" / "motor.wav", w, 0.4f) && ok;
        list << "motor motor.wav\n";
    } else if (kind == ComponentKind::Generator) {
        const double rated = te::dyn::infoNumber(def, "info.rated_rpm") > 0.0 ? te::dyn::infoNumber(def, "info.rated_rpm") : 1000.0;
        const double poles = te::dyn::infoNumber(def, "info.poles") > 0.0 ? te::dyn::infoNumber(def, "info.poles") : 8.0;
        auto w = whine(6.0 * rated / 60.0 * poles / 2.0, true, 31); // six-pulse rectifier ripple
        ok = writeWav(dir / "sounds" / "generator.wav", w, 0.4f) && ok;
        list << "generator generator.wav\n";
    }
    list.close();
    if (!ok) return {};
    std::ofstream st(dir / "stamp.txt", std::ios::binary);
    st << want;
    return dir;
}

} // namespace game
