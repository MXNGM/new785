#pragma once

// Player menus (T3.5 alpha): main menu over an orbiting view of a station, pause menu (Esc) and settings.
// The full launcher stays behind "Wybierz stację i skład" (debug style).

#include <string>

namespace game {

enum class MenuAction { None, Play, Choose, Editor, Generator, Depot, Quit, Resume, BackToMenu };

struct MenuInfo {
    std::string lastStation; // "" = no last session
    std::string lastConsist;
    bool canPlay = false;
    bool loading = false; // the background station is still loading
};

// Player settings shown in the menus (the app applies and saves them).
struct PlayerSettings {
    bool vsync = true;
    int fpsLimit = 240;
    float volume = 1.f; // 0..1 of the master volume
    bool vertexSnap = false;
    bool nearestTextures = false;
    bool fxaa = true;
};

class MainMenu {
public:
    [[nodiscard]] MenuAction drawMain(const MenuInfo& info, PlayerSettings& settings, bool& settingsChanged);
    [[nodiscard]] MenuAction drawPause(PlayerSettings& settings, bool& settingsChanged);
    void closeSettings() noexcept { m_settings = false; }

private:
    bool drawSettings(PlayerSettings& settings);
    bool m_settings = false;
};

} // namespace game
