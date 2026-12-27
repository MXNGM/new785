#pragma once

// Sounds of the driven loco from model/sounds.txt (written by the E3D import):
//   engine <rpm> <file>          engine samples, crossfaded by rpm, pitch = rpm / <rpm>
//   engine_stop <file>           played once when the engine stops
//   turbo | motor | running | oilpump <file>   loops driven by load, speed
//   brake <km/h> <file>          brake noise by speed
//   squeal <km/h> <file|->       brake squeal on hard braking, by speed
//   horn | horn_high <start|-> <loop> <stop|->   low (horn1) and high (horn2) tone
//   air | air_fill | air_emergency <file>   driver's valve hiss: pipe venting, pipe filling, emergency
//   unbrake <file>               brake cylinders releasing
//   emergency <begin|-> <loop|-> <end|->     emergency brake valve on the vehicle
//   sand | releaser | compressor | fuelpump <file>   loops while working
//   coupler_attach | coupler_detach | hose_attach | hose_detach <file>
//   ctl <control> <inc|-> <dec|->     cab control moved up/down (te::assets kCtl*)
//   ctlpos <control> <position> <file> cab control moved to a position
//   relay <file>                 traction relay: controller position changed, engine started
//   radiostop <file>             loop while the radio-stop is active
//   air_wave <file>              driver's valve release wave (airsound4), decays after moving to fill
//   air_time <file>              driver's valve time chamber bleeding (airsound5), long and quiet after fill
//   local_apply | local_release <file>   auxiliary (independent) brake applying / releasing hiss
//   radiocall3 <file>            radio call 3 (ZEW 3) tone, once per press
//   ignition <file>              played once when the engine starts running
//   buzzer <file>                loop while the vigilance warning sounds
//   tick <file>                  speed recorder (Hasler) tick, each needle refresh
//   tacho <km/h> <file>          speed recorder clockwork loop by speed

#include "te/audio/audio.hpp"

#include "te/assets/model785.hpp"

#include <glm/vec3.hpp>

#include <array>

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
    bool fuelPump = false;
    bool compressor = false;
    bool sand = false;
    bool releaser = false;
    bool emergency = false; // driver's valve in emergency
    double pipe = 0.0;      // brake pipe [bar]
    double cylinder = 0.0;  // brake cylinder [bar]
    double dt = 0.0;        // frame time [s]
    const std::array<float, te::assets::kCtlCount>* controls = nullptr; // cab controls (switch sounds)
    double load = 0.0;     // 0..1
    double speed = 0.0;    // m/s, absolute
    double brake = 0.0;    // brake cylinder 0..1
    bool horn = false;
    bool hornHigh = false;
    bool inCab = false;     // engine and outside noise muffled
    float speedKmh = 0.f;   // as shown by the speed recorder
    bool haslerTick = false;
    bool vigilanceWarn = false; // vigilance warning (buzzer) active
    int notch = 0;              // controller position
    int valve = 0;              // brake valve position (te::dyn::ValvePosition)
    double independent = 0.0;   // auxiliary brake 0..1
    bool radioStop = false;     // radio-stop active with the radio on
    bool radioCall3 = false;    // call 3 button held with the radio on and the channel not 10
    glm::vec3 cabOffset{0.f, 0.f, 1000.f}; // driver's seat minus listener [m]
};

class LocoSound {
public:
    // Loads modelDir/sounds.txt (replaces the previous loco's sounds). Missing file = silence.
    void load(te::audio::AudioEngine& audio, const std::filesystem::path& modelDir);
    void clear(te::audio::AudioEngine& audio);
    // `offset` = loco position minus listener position, world axes [m].
    void update(te::audio::AudioEngine& audio, const LocoSoundState& s, const glm::vec3& offset);
    void coupling(te::audio::AudioEngine& audio, bool coupler, bool attach, const glm::vec3& at);
    [[nodiscard]] const std::filesystem::path& modelDir() const noexcept { return m_dir; }
    void setGain(float gain) noexcept { m_gain = gain; }

private:
    using Id = te::audio::SoundId;
    static constexpr Id kNone = te::audio::kNoSound;
    void loop(te::audio::AudioEngine& audio, Id id, float volume, float pitch, const glm::vec3& at, bool fade = true);
    struct Horn {
        Id start = kNone, loop = kNone, stop = kNone;
        bool on = false;
    };
    void horn(te::audio::AudioEngine& audio, Horn& h, bool held, float volume, const glm::vec3& at);
    Horn m_horns[2];
    std::vector<std::pair<Id, float>> m_level; // faded volume per looping sound
    float m_dt = 0.f;
    float m_gain = 1.f;
    float m_cab = 0.f; // 0 outside .. 1 in the cab (smoothed)
    void once(te::audio::AudioEngine& audio, Id id, float volume, const glm::vec3& at);
    void controlSounds(te::audio::AudioEngine& audio, const std::array<float, te::assets::kCtlCount>& c, const glm::vec3& at);

    std::filesystem::path m_dir;
    std::vector<std::pair<double, Id>> m_engine; // rpm, sound (sorted)
    std::vector<std::pair<double, Id>> m_brake;  // km/h, sound (sorted)
    std::vector<std::pair<double, Id>> m_tacho;  // km/h, sound (sorted)
    std::vector<std::pair<double, Id>> m_squeal; // km/h, sound or kNone (sorted)
    struct Control {
        Id inc = kNone, dec = kNone;
        std::vector<std::pair<int, Id>> positions;
    };
    std::array<Control, te::assets::kCtlCount> m_ctl{};
    std::array<int, te::assets::kCtlCount> m_ctlStep{};
    bool m_ctlSeen = false;
    Id m_tick = kNone;
    Id m_ignition = kNone, m_buzzer = kNone, m_relay = kNone, m_radioStop = kNone, m_radioCall3 = kNone;
    Id m_airWave = kNone, m_airTime = kNone, m_localApply = kNone, m_localRelease = kNone;
    int m_prevNotch = 0, m_prevValve = 0;
    bool m_seeded = false, m_prevRunning = false, m_prevCall3 = false;
    float m_wave = 0.f, m_timeChamber = 0.f, m_indRate = 0.f;
    double m_lastIndependent = -1.0;
    std::vector<Id> m_all;
    Id m_engineStop = kNone, m_turbo = kNone, m_motor = kNone, m_running = kNone, m_oilPump = kNone, m_fuelPump = kNone;
    Id m_air = kNone, m_airFill = kNone, m_airEmergency = kNone, m_unbrake = kNone, m_sand = kNone, m_releaser = kNone,
       m_compressor = kNone;
    Id m_emBegin = kNone, m_emLoop = kNone, m_emEnd = kNone;
    Id m_couplerOn = kNone, m_couplerOff = kNone, m_hoseOn = kNone, m_hoseOff = kNone;
    bool m_emOn = false;
    double m_lastPipe = -1.0, m_lastCylinder = -1.0;
    float m_pipeRate = 0.f, m_cylRate = 0.f; // smoothed [bar/s]
    float m_oilLevel = 0.f;                   // oil pump spin-up 0..1
    bool m_wasRunning = false;
};

} // namespace game
