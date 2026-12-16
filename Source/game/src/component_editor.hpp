#pragma once

// "Edytor komponentow": engines (.785.eng), generators (.785.gen) and gearboxes (.785.gbx) in assets/mods/engines/.
// A form driven by one field table per kind, live charts; comments and unknown keys of the file are kept.

#include "te/audio/audio.hpp"
#include "te/dyn/diesel_electric.hpp"
#include "te/dyn/engine_def.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace game {

class ComponentEditor {
public:
    void setAssetsDir(std::filesystem::path assets) {
        m_dir = std::move(assets) / "mods" / "engines";
        m_scanned = false;
    }
    void open(std::string pick = {}) {
        m_open = true;
        m_scanned = false;
        const auto prefixed = [&](const char* tag, te::dyn::ComponentKind kind) {
            const std::string t = tag;
            if (pick.rfind(t, 0) != 0) return;
            pick = pick.substr(t.size());
            m_kind = kind;
        };
        prefixed("tm:", te::dyn::ComponentKind::TractionMotor); // --component-editor "tm:<name>", "gen:", "gbx:"
        prefixed("gen:", te::dyn::ComponentKind::Generator);
        prefixed("gbx:", te::dyn::ComponentKind::Gearbox);
        m_pick = std::move(pick);
    }
    [[nodiscard]] bool isOpen() const noexcept { return m_open; }
    void close() {
        m_open = false;
        silence();
    }
    void setAudio(te::audio::AudioEngine* audio) noexcept { m_audio = audio; }
    void silence();
    // Name of the saved engine the user wants to try in the depot (3D, sound), once.
    [[nodiscard]] std::optional<std::string> takeTest() {
        auto r = std::move(m_test);
        m_test.reset();
        return r;
    }
    void draw();
    // True once after a save or delete (the game must reload its component lists).
    [[nodiscard]] bool takeChanged() noexcept {
        const bool r = m_changed;
        m_changed = false;
        return r;
    }

    struct Field {
        const char* key;
        const char* group;
        const char* label;
        const char* unit;
        double min, max, def;
        const char* tip;
        bool text = false;
    };

private:
    struct Entry {
        std::filesystem::path path;
        std::string name;
    };
    void scan();
    void load(const std::filesystem::path& path);
    void save(const std::filesystem::path& path);
    void create(const std::string& name);
    [[nodiscard]] const std::vector<Field>& fields() const;
    [[nodiscard]] std::string get(const std::string& key, std::string* comment = nullptr) const;
    void set(const std::string& key, const std::string& value);
    void clearComment(const std::string& key);
    [[nodiscard]] double number(const std::string& key, double fallback) const;
    void drawLibrary(float width, float height);
    void drawForm(float x, float width, float height);
    void drawCharts(float x, float width, float height);
    static void drawPlot(const char* title, float width, float height, const std::vector<std::pair<float, float>>& a,
                         const std::vector<std::pair<float, float>>& b, const char* xLabel, const char* yA, const char* yB);
    [[nodiscard]] std::vector<std::string> soundPacks() const;

    std::filesystem::path m_dir;
    bool m_open = false;
    std::optional<std::string> m_test;
    // Test bench: the engine as edited, running on the same diesel model as the game.
    void rebuildBench();
    void drawBench(float width);
    void drawEngineView(float width, bool running);
    void drawGeneratorBench(float width);
    void drawEngine3D(float width, double rpm, bool running);
    void drawDesign(float width);
    void drawMotorBench(float width);
    void playMotorSound(double rpm, double rated, double level);
    te::audio::SoundId m_motSnd = te::audio::kNoSound;
    float m_motVolt = 0.f, m_motLoad = 0.3f, m_motSpeedUp = 20.f;
    double m_motTemp = 20.0, m_motTime = 0.0, m_motLast = 0.0;
    bool m_motTripped = false;
    std::vector<float> m_traceMotRpm, m_traceMotTemp;
    void refreshPreviewSounds(te::dyn::ComponentKind kind);
    void playEngineSound(double rpm, bool running, double load);
    void playGeneratorSound(double rpm, double rated, double level);
    te::audio::AudioEngine* m_audio = nullptr;
    struct Voice {
        double rpm;
        te::audio::SoundId id;
    };
    std::vector<Voice> m_voices;
    te::audio::SoundId m_stopSnd = te::audio::kNoSound, m_turboSnd = te::audio::kNoSound, m_genSnd = te::audio::kNoSound;
    std::string m_prevText;
    bool m_sound = true, m_prevRunning = false;
    [[nodiscard]] double designPowerKw() const;
    void writeDerivedPower();
    float m_yaw = 0.7f, m_pitch = 0.5f;
    bool m_autoSpin = true;
    double m_crank = 100.0;
    float m_slow = 30.f;
    float m_genRpm = 0.f, m_genLoad = 0.f, m_genSpeed = 0.f;
    bool m_genOn = false;
    double m_genExc = 0.0, m_genTime = 0.0, m_genLast = 0.0;
    float m_genAngle = 0.f;
    std::vector<float> m_traceExc, m_traceAmp;
    static void drawDial(float cx, float cy, float radius, float fraction, float warnFrom, const char* label, const char* text);
    te::dyn::DieselDef m_benchDef;
    te::dyn::DieselState m_bench;
    std::string m_benchText;
    bool m_benchOk = false;
    bool m_benchBattery = true, m_benchFuel = true, m_benchOil = true;
    float m_benchNotch = 0.f, m_benchLoad = 0.f;
    double m_benchTime = 0.0;
    std::vector<float> m_traceRpm, m_traceTemp;
    std::string m_pick; // entry to select once the list is scanned (tests, screenshots)
    bool m_scanned = false;
    bool m_changed = false;
    te::dyn::ComponentKind m_kind = te::dyn::ComponentKind::Engine;
    std::vector<Entry> m_entries;
    char m_search[64] = {};
    int m_selected = -1;
    std::filesystem::path m_path;
    std::vector<std::string> m_lines; // the file as text: comments and unknown keys survive
    bool m_dirty = false;
    std::string m_message;
    std::string m_error;
    char m_saveAs[96] = {};
    bool m_confirmDelete = false;
};

} // namespace game
