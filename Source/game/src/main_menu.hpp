#pragma once

// Player menus (T3.5 alpha): main menu as a departures poster over an orbiting view of a station, pause menu
// (Esc) and settings (basic and advanced). The full launcher stays behind "Nowa jazda".

#include "te/render/renderer.hpp"

#include <string>
#include <vector>

namespace game {

enum class MenuAction { None, Play, Choose, Editor, Generator, Depot, Quit, Resume, BackToMenu, Save, LoadSave, DeleteSave, WorldCreator, Import, ComponentEditor };

struct MenuInfo {
    std::string lastJourney; // "Wrocław Główny, sm42 + 4 × 430wa"; "" = no last session
    bool canPlay = false;
    std::vector<std::string> saves; // labels of saved games, newest first
};

struct SmokeSettings {
    float density = 3.f, opacity = 1.f, size = 1.3f, darkness = 1.f, rise = 1.f, life = 1.f, cold = 1.f;
};

// Everything the settings window edits (the app applies and saves it).
struct SettingsState {
    bool vsync = true;
    bool fullscreen = false;
    int fpsLimit = 240;
    float volume = 1.f; // 0..1 of the master volume
    float ambientVolume = 1.f;
    float trainVolume = 1.f;
    int quality = 2;    // te::render::QualityPreset
    te::render::LookSettings look;
    SmokeSettings smoke;
    std::vector<std::string> skies;
    int sky = -1; // -1 = plain gradient
    float skyTurn = 0.f;
    float treeDistance = 1500.f;
};

class MainMenu {
public:
    [[nodiscard]] MenuAction drawMain(const MenuInfo& info, SettingsState& settings, bool& settingsChanged);
    [[nodiscard]] MenuAction drawPause(SettingsState& settings, bool& settingsChanged);
    // Full screen while a station loads: its name on a station sign.
    static void drawLoading(const std::string& station, float progress = -1.f);
    [[nodiscard]] bool settingsOpen() const noexcept { return m_settings; }
    // Index into MenuInfo::saves after LoadSave / DeleteSave.
    [[nodiscard]] int pickedSave() const noexcept { return m_pickedSave; }
    void closeSettings() noexcept { m_settings = false; }

private:
    bool drawSettings(SettingsState& settings, float left);
    bool drawSaves(const MenuInfo& info, float left, MenuAction& action);
    void drawTools(float left, MenuAction& action);
    bool m_settings = false;
    bool m_saves = false;
    bool m_tools = false;
    int m_pickedSave = -1;
    bool m_confirmReset = false;
    int m_tab = 0;
};

} // namespace game
