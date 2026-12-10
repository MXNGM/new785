#pragma once

// Look of the player UI (T3.5 alpha): graphite panels, railway yellow accent, sharp corners, a readable font
// with Polish letters. Debug windows (F1, F2, F3, tools) keep a compact blue-grey style via DebugStyle.

#include <filesystem>

struct ImFont;

namespace game::ui {

inline constexpr float kTextSize = 18.f;
inline constexpr float kDebugTextSize = 14.f;

// Loads the UI font (assets/fonts/ui.ttf, else Segoe UI / Arial from Windows, else ImGui's own) and sets the style.
void setup(const std::filesystem::path& assetsDir);
[[nodiscard]] ImFont* textFont();
[[nodiscard]] ImFont* boldFont();

// Scope: windows drawn inside look like debug tools (smaller text, blue-grey frames).
class DebugStyle {
public:
    DebugStyle();
    ~DebugStyle();
    DebugStyle(const DebugStyle&) = delete;
    DebugStyle& operator=(const DebugStyle&) = delete;
};

// Big menu button, full `width`; returns true when clicked.
bool menuButton(const char* label, float width, bool enabled = true);
// Text in the bold font at `size` pixels.
void heading(const char* text, float size);

} // namespace game::ui
