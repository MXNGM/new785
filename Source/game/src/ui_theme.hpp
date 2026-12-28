#pragma once

// Look of the player UI (T3.5 alpha), taken from Polish railway signage: the yellow departures poster and
// the navy station signs with white letters. Bahnschrift (DIN) for headings, menu rows and numbers,
// Segoe UI for small text. Debug windows (F1, F2, F3, tools) keep a compact blue-grey style via DebugStyle.

#include <imgui.h>

#include <filesystem>
#include <string>

namespace game::ui {

inline constexpr float kTextSize = 19.f;
inline constexpr float kDebugTextSize = 14.f;

inline constexpr ImU32 kPoster = IM_COL32(242, 194, 0, 255);  // departures poster yellow
inline constexpr ImU32 kNavy = IM_COL32(18, 48, 90, 255);     // station sign navy
inline constexpr ImU32 kNavyDeep = IM_COL32(11, 30, 58, 255); // panels
inline constexpr ImU32 kSignWhite = IM_COL32(244, 244, 239, 255);
inline constexpr ImU32 kConcrete = IM_COL32(154, 160, 166, 255);
inline constexpr ImU32 kSignal = IM_COL32(200, 16, 46, 255);

// Loads the fonts (assets/fonts/ui.ttf and display.ttf first, else Segoe UI and Bahnschrift from Windows)
// and sets the style.
void setup(const std::filesystem::path& assetsDir);
[[nodiscard]] ImFont* textFont();
[[nodiscard]] ImFont* displayFont();
// Dimmed full-screen overlay with a centred bar (fraction < 0 = indeterminate); call while a blocking step is about to run.
void busyOverlay(const char* text, float fraction = -1.f, const char* detail = nullptr);

// Scope: windows drawn inside look like debug tools (smaller text, blue-grey frames).
class DebugStyle {
public:
    DebugStyle();
    ~DebugStyle();
    DebugStyle(const DebugStyle&) = delete;
    DebugStyle& operator=(const DebugStyle&) = delete;
};

enum class RowStyle { Poster, Panel, Danger };
// One menu row, full `width`: label in the display font, optional `detail` line under it. Hover and keyboard
// focus fill the row. Returns true when clicked.
bool menuRow(const char* label, const char* detail, float width, RowStyle style, bool enabled = true, bool selected = false);
// Short message in the top right corner for a few seconds (error = red bar, else yellow).
void toast(std::string text, bool error = false);
void drawToasts(float top = 24.f, float right = 24.f);

// Section title in poster yellow with space around it.
void heading(const char* text);
// Big yellow button (primary action).
bool bigButton(const char* text, ImVec2 size, bool enabled);
// Small square button with a symbol (+, -, x).
bool chip(const char* id, const char* symbol, float size = 30.f);
// Outlined button; `on` = selected (yellow frame), yellow fill on hover.
bool tile(const char* text, float width, float height = 40.f, bool on = false);
// Grey text that underlines on hover; true when clicked.
bool textLink(const char* text);

// Text in the display font at `size` pixels and `color`.
void display(const char* text, float size, ImU32 color);

} // namespace game::ui
