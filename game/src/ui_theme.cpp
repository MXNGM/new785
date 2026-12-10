#include "ui_theme.hpp"

#include <imgui.h>

#include <array>
#include <system_error>

namespace game::ui {
namespace {

ImFont* g_text = nullptr;
ImFont* g_bold = nullptr;

ImFont* loadFirst(std::initializer_list<std::filesystem::path> paths) {
    ImGuiIO& io = ImGui::GetIO();
    for (const auto& p : paths) {
        std::error_code ec;
        if (!std::filesystem::exists(p, ec)) continue;
        if (ImFont* f = io.Fonts->AddFontFromFileTTF(p.string().c_str(), kTextSize)) return f;
    }
    return nullptr;
}

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.f) { return {r / 255.f, g / 255.f, b / 255.f, a}; }

void gameStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowPadding = {14.f, 12.f};
    s.FramePadding = {10.f, 6.f};
    s.ItemSpacing = {10.f, 8.f};
    s.ItemInnerSpacing = {8.f, 6.f};
    s.ScrollbarSize = 14.f;
    s.GrabMinSize = 12.f;
    s.WindowRounding = 2.f;
    s.ChildRounding = 2.f;
    s.FrameRounding = 2.f;
    s.PopupRounding = 2.f;
    s.ScrollbarRounding = 2.f;
    s.GrabRounding = 1.f;
    s.TabRounding = 2.f;
    s.WindowBorderSize = 1.f;
    s.FrameBorderSize = 0.f;
    s.WindowTitleAlign = {0.02f, 0.5f};
    s.FontSizeBase = kTextSize;
    ImVec4* c = s.Colors;
    const ImVec4 accent = rgb(240, 192, 40);
    c[ImGuiCol_Text] = rgb(232, 228, 214);
    c[ImGuiCol_TextDisabled] = rgb(140, 136, 124);
    c[ImGuiCol_WindowBg] = rgb(22, 24, 26, 0.94f);
    c[ImGuiCol_ChildBg] = rgb(0, 0, 0, 0.f);
    c[ImGuiCol_PopupBg] = rgb(28, 30, 33, 0.97f);
    c[ImGuiCol_Border] = rgb(240, 192, 40, 0.28f);
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.f);
    c[ImGuiCol_FrameBg] = rgb(44, 47, 51);
    c[ImGuiCol_FrameBgHovered] = rgb(62, 66, 70);
    c[ImGuiCol_FrameBgActive] = rgb(78, 82, 86);
    c[ImGuiCol_TitleBg] = rgb(30, 32, 35);
    c[ImGuiCol_TitleBgActive] = rgb(46, 42, 26);
    c[ImGuiCol_TitleBgCollapsed] = rgb(30, 32, 35, 0.8f);
    c[ImGuiCol_MenuBarBg] = rgb(30, 32, 35);
    c[ImGuiCol_ScrollbarBg] = rgb(18, 19, 21, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = rgb(70, 72, 76);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(96, 98, 102);
    c[ImGuiCol_ScrollbarGrabActive] = accent;
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_SliderGrab] = rgb(200, 160, 40);
    c[ImGuiCol_SliderGrabActive] = accent;
    c[ImGuiCol_Button] = rgb(48, 51, 55);
    c[ImGuiCol_ButtonHovered] = rgb(120, 96, 28);
    c[ImGuiCol_ButtonActive] = rgb(176, 138, 30);
    c[ImGuiCol_Header] = rgb(60, 56, 40);
    c[ImGuiCol_HeaderHovered] = rgb(120, 96, 28);
    c[ImGuiCol_HeaderActive] = rgb(176, 138, 30);
    c[ImGuiCol_Separator] = rgb(240, 192, 40, 0.25f);
    c[ImGuiCol_SeparatorHovered] = rgb(240, 192, 40, 0.6f);
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = rgb(240, 192, 40, 0.2f);
    c[ImGuiCol_ResizeGripHovered] = rgb(240, 192, 40, 0.6f);
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = rgb(40, 42, 46);
    c[ImGuiCol_TabHovered] = rgb(120, 96, 28);
    c[ImGuiCol_TabSelected] = rgb(70, 62, 36);
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_TextSelectedBg] = rgb(240, 192, 40, 0.35f);
    c[ImGuiCol_NavCursor] = accent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.55f);
}

// Debug windows: the old dark ImGui look, compact.
constexpr std::array kDebugColors{
    std::pair{ImGuiCol_WindowBg, ImVec4{0.06f, 0.07f, 0.09f, 0.92f}},
    std::pair{ImGuiCol_TitleBg, ImVec4{0.09f, 0.12f, 0.20f, 1.f}},
    std::pair{ImGuiCol_TitleBgActive, ImVec4{0.16f, 0.29f, 0.48f, 1.f}},
    std::pair{ImGuiCol_Border, ImVec4{0.43f, 0.50f, 0.56f, 0.5f}},
    std::pair{ImGuiCol_FrameBg, ImVec4{0.16f, 0.29f, 0.48f, 0.54f}},
    std::pair{ImGuiCol_FrameBgHovered, ImVec4{0.26f, 0.59f, 0.98f, 0.4f}},
    std::pair{ImGuiCol_Button, ImVec4{0.26f, 0.59f, 0.98f, 0.4f}},
    std::pair{ImGuiCol_ButtonHovered, ImVec4{0.26f, 0.59f, 0.98f, 1.f}},
    std::pair{ImGuiCol_Header, ImVec4{0.26f, 0.59f, 0.98f, 0.31f}},
    std::pair{ImGuiCol_HeaderHovered, ImVec4{0.26f, 0.59f, 0.98f, 0.8f}},
    std::pair{ImGuiCol_CheckMark, ImVec4{0.26f, 0.59f, 0.98f, 1.f}},
    std::pair{ImGuiCol_SliderGrab, ImVec4{0.24f, 0.52f, 0.88f, 1.f}},
};

} // namespace

void setup(const std::filesystem::path& assetsDir) {
    g_text = loadFirst({assetsDir / "fonts" / "ui.ttf", "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"});
    g_bold = loadFirst({assetsDir / "fonts" / "ui_bold.ttf", "C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"});
    if (!g_text) g_text = ImGui::GetIO().Fonts->AddFontDefault();
    if (!g_bold) g_bold = g_text;
    ImGui::GetIO().FontDefault = g_text;
    gameStyle();
}

ImFont* textFont() { return g_text; }
ImFont* boldFont() { return g_bold; }

DebugStyle::DebugStyle() {
    ImGui::PushFont(nullptr, kDebugTextSize);
    for (const auto& [col, value] : kDebugColors) ImGui::PushStyleColor(col, value);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7.f, 6.f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {5.f, 2.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6.f, 4.f});
}

DebugStyle::~DebugStyle() {
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(static_cast<int>(kDebugColors.size()));
    ImGui::PopFont();
}

bool menuButton(const char* label, float width, bool enabled) {
    ImGui::PushFont(g_bold, 22.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0.f, 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {20.f, 6.f});
    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::Button(label, {width, 46.f});
    ImGui::EndDisabled();
    ImGui::PopStyleVar(2);
    ImGui::PopFont();
    return clicked;
}

void heading(const char* text, float size) {
    ImGui::PushFont(g_bold, size);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

} // namespace game::ui
