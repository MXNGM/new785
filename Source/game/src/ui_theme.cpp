#include "ui_theme.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <system_error>
#include <utility>
#include <vector>

namespace game::ui {
namespace {

ImFont* g_text = nullptr;
ImFont* g_display = nullptr;

struct Toast {
    std::string text;
    bool error = false;
    double born = 0.0;
};
std::vector<Toast> g_toasts;
constexpr double kToastLife = 4.0;

ImFont* loadFirst(std::initializer_list<std::filesystem::path> paths) {
    ImGuiIO& io = ImGui::GetIO();
    for (const auto& p : paths) {
        std::error_code ec;
        if (!std::filesystem::exists(p, ec)) continue;
        if (ImFont* f = io.Fonts->AddFontFromFileTTF(p.string().c_str(), kTextSize)) return f;
    }
    return nullptr;
}

ImVec4 col(ImU32 c, float a = -1.f) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    if (a >= 0.f) v.w = a;
    return v;
}

void gameStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowPadding = {28.f, 24.f};
    s.FramePadding = {10.f, 7.f};
    s.ItemSpacing = {12.f, 10.f};
    s.ItemInnerSpacing = {10.f, 6.f};
    s.ScrollbarSize = 12.f;
    s.GrabMinSize = 14.f;
    s.WindowRounding = 0.f;
    s.ChildRounding = 0.f;
    s.FrameRounding = 1.f;
    s.PopupRounding = 0.f;
    s.ScrollbarRounding = 0.f;
    s.GrabRounding = 1.f;
    s.TabRounding = 0.f;
    s.WindowBorderSize = 0.f;
    s.FrameBorderSize = 0.f;
    s.TabBarBorderSize = 2.f;
    s.WindowTitleAlign = {0.f, 0.5f};
    s.FontSizeBase = kTextSize;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = col(kSignWhite);
    c[ImGuiCol_TextDisabled] = col(kConcrete);
    c[ImGuiCol_WindowBg] = col(kNavyDeep, 0.97f);
    c[ImGuiCol_ChildBg] = col(kNavyDeep, 0.f);
    c[ImGuiCol_PopupBg] = col(kNavyDeep, 0.99f);
    c[ImGuiCol_Border] = col(kPoster, 0.35f);
    c[ImGuiCol_BorderShadow] = col(kNavyDeep, 0.f);
    c[ImGuiCol_FrameBg] = col(kNavy);
    c[ImGuiCol_FrameBgHovered] = ImVec4{0.14f, 0.32f, 0.56f, 1.f};
    c[ImGuiCol_FrameBgActive] = ImVec4{0.18f, 0.38f, 0.64f, 1.f};
    c[ImGuiCol_TitleBg] = col(kNavy);
    c[ImGuiCol_TitleBgActive] = col(kNavy);
    c[ImGuiCol_TitleBgCollapsed] = col(kNavy, 0.8f);
    c[ImGuiCol_MenuBarBg] = col(kNavy);
    c[ImGuiCol_ScrollbarBg] = col(kNavyDeep, 0.f);
    c[ImGuiCol_ScrollbarGrab] = col(kNavy);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4{0.18f, 0.38f, 0.64f, 1.f};
    c[ImGuiCol_ScrollbarGrabActive] = col(kPoster);
    c[ImGuiCol_CheckMark] = col(kPoster);
    c[ImGuiCol_SliderGrab] = col(kPoster);
    c[ImGuiCol_SliderGrabActive] = col(kSignWhite);
    c[ImGuiCol_Button] = col(kNavy);
    c[ImGuiCol_ButtonHovered] = ImVec4{0.18f, 0.38f, 0.64f, 1.f};
    c[ImGuiCol_ButtonActive] = col(kPoster);
    c[ImGuiCol_Header] = col(kNavy);
    c[ImGuiCol_HeaderHovered] = ImVec4{0.18f, 0.38f, 0.64f, 1.f};
    c[ImGuiCol_HeaderActive] = ImVec4{0.22f, 0.44f, 0.72f, 1.f};
    c[ImGuiCol_Separator] = col(kSignWhite, 0.14f);
    c[ImGuiCol_SeparatorHovered] = col(kPoster, 0.6f);
    c[ImGuiCol_SeparatorActive] = col(kPoster);
    c[ImGuiCol_ResizeGrip] = col(kPoster, 0.2f);
    c[ImGuiCol_ResizeGripHovered] = col(kPoster, 0.6f);
    c[ImGuiCol_ResizeGripActive] = col(kPoster);
    c[ImGuiCol_Tab] = col(kNavyDeep, 0.f);
    c[ImGuiCol_TabHovered] = col(kNavy);
    c[ImGuiCol_TabSelected] = col(kNavy);
    c[ImGuiCol_TabSelectedOverline] = col(kPoster);
    c[ImGuiCol_PlotHistogram] = col(kPoster);
    c[ImGuiCol_TextSelectedBg] = col(kPoster, 0.35f);
    c[ImGuiCol_NavCursor] = col(kPoster);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4{0.f, 0.f, 0.f, 0.55f};
}

// Debug windows: the old dark ImGui look, compact.
constexpr std::array kDebugColors{
    std::pair{ImGuiCol_Text, ImVec4{1.f, 1.f, 1.f, 1.f}},
    std::pair{ImGuiCol_WindowBg, ImVec4{0.06f, 0.07f, 0.09f, 0.92f}},
    std::pair{ImGuiCol_TitleBg, ImVec4{0.09f, 0.12f, 0.20f, 1.f}},
    std::pair{ImGuiCol_TitleBgActive, ImVec4{0.16f, 0.29f, 0.48f, 1.f}},
    std::pair{ImGuiCol_Border, ImVec4{0.43f, 0.50f, 0.56f, 0.5f}},
    std::pair{ImGuiCol_FrameBg, ImVec4{0.16f, 0.29f, 0.48f, 0.54f}},
    std::pair{ImGuiCol_FrameBgHovered, ImVec4{0.26f, 0.59f, 0.98f, 0.4f}},
    std::pair{ImGuiCol_Button, ImVec4{0.26f, 0.59f, 0.98f, 0.4f}},
    std::pair{ImGuiCol_ButtonHovered, ImVec4{0.26f, 0.59f, 0.98f, 1.f}},
    std::pair{ImGuiCol_ButtonActive, ImVec4{0.06f, 0.53f, 0.98f, 1.f}},
    std::pair{ImGuiCol_Header, ImVec4{0.26f, 0.59f, 0.98f, 0.31f}},
    std::pair{ImGuiCol_HeaderHovered, ImVec4{0.26f, 0.59f, 0.98f, 0.8f}},
    std::pair{ImGuiCol_CheckMark, ImVec4{0.26f, 0.59f, 0.98f, 1.f}},
    std::pair{ImGuiCol_SliderGrab, ImVec4{0.24f, 0.52f, 0.88f, 1.f}},
    std::pair{ImGuiCol_SliderGrabActive, ImVec4{0.26f, 0.59f, 0.98f, 1.f}},
};

} // namespace

void setup(const std::filesystem::path& assetsDir) {
    g_text = loadFirst({assetsDir / "fonts" / "ui.ttf", "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"});
    g_display = loadFirst({assetsDir / "fonts" / "display.ttf", "C:/Windows/Fonts/bahnschrift.ttf", "C:/Windows/Fonts/segoeuib.ttf"});
    if (!g_text) g_text = ImGui::GetIO().Fonts->AddFontDefault();
    if (!g_display) g_display = g_text;
    ImGui::GetIO().FontDefault = g_text;
    gameStyle();
}

ImFont* textFont() { return g_text; }
ImFont* displayFont() { return g_display; }

DebugStyle::DebugStyle() {
    ImGui::PushFont(nullptr, kDebugTextSize);
    for (const auto& [c, value] : kDebugColors) ImGui::PushStyleColor(c, value);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7.f, 6.f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {5.f, 2.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6.f, 4.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 3.f);
}

DebugStyle::~DebugStyle() {
    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(static_cast<int>(kDebugColors.size()));
    ImGui::PopFont();
}

bool menuRow(const char* label, const char* detail, float width, RowStyle style, bool enabled, bool selected) {
    const bool hasDetail = detail && *detail;
    const float height = hasDetail ? 74.f : 54.f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("##anim");
    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton("##row", {width, height});
    ImGui::EndDisabled();
    ImGui::PopID();
    const bool hot = enabled && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    const bool held = hot && ImGui::IsItemActive();
    // Hover: the bar slides in from the left, letters change colour where it has passed; click: a short flash.
    ImGuiStorage* st = ImGui::GetStateStorage();
    float& t = *st->GetFloatRef(id, 0.f);
    float& flash = *st->GetFloatRef(id + 1, 0.f);
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
    t = hot ? std::min(1.f, t + dt * 7.f) : std::max(0.f, t - dt * 5.f);
    if (clicked) flash = 1.f;
    flash = std::max(0.f, flash - dt * 4.f);
    const float e = 1.f - (1.f - t) * (1.f - t) * (1.f - t);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 q{p.x + width, p.y + height};
    const bool onPoster = style != RowStyle::Panel;
    const ImU32 text = !enabled ? (onPoster ? IM_COL32(18, 48, 90, 90) : IM_COL32(154, 160, 166, 110)) : onPoster ? kNavy : kSignWhite;
    const ImU32 sub = !enabled ? text : onPoster ? IM_COL32(18, 48, 90, 170) : kConcrete;
    const ImU32 fill = style == RowStyle::Poster ? kNavy : style == RowStyle::Danger ? kSignal : kPoster;
    const ImU32 hotText = style == RowStyle::Poster ? kPoster : style == RowStyle::Danger ? kSignWhite : kNavy;
    const ImU32 hotSub = style == RowStyle::Poster ? IM_COL32(242, 194, 0, 210) : style == RowStyle::Danger ? kSignWhite : IM_COL32(18, 48, 90, 210);
    const ImU32 rule = onPoster ? IM_COL32(18, 48, 90, 70) : IM_COL32(244, 244, 239, 28);
    dl->AddLine({p.x, q.y - 0.5f}, {q.x, q.y - 0.5f}, rule);
    if (selected) {
        dl->AddRectFilled(p, q, onPoster ? IM_COL32(18, 48, 90, 34) : IM_COL32(244, 244, 239, 18));
        dl->AddRectFilled(p, {p.x + 6.f, q.y}, onPoster ? kNavy : kPoster);
    }
    const float edge = p.x + width * e;
    if (e > 0.001f) {
        dl->AddRectFilled(p, {edge, q.y}, fill);
        if (e < 0.999f) dl->AddRectFilled({edge - 3.f, p.y}, {edge, q.y}, kSignWhite);
    }
    if (flash > 0.f) dl->AddRectFilled(p, q, IM_COL32(255, 255, 255, static_cast<int>(flash * 90.f)));
    if (held) dl->AddRectFilled(p, {p.x + 6.f, q.y}, onPoster ? kPoster : kNavyDeep);
    const float shift = 10.f * e;
    const ImVec2 at{p.x + 16.f + shift, p.y + 10.f};
    const ImVec2 subAt{p.x + 16.f + shift, p.y + 44.f};
    auto drawText = [&](ImU32 main, ImU32 second) {
        dl->AddText(g_display, 30.f, at, main, label);
        if (hasDetail) dl->AddText(g_text, 19.f, subAt, second, detail);
    };
    if (e < 0.999f) {
        dl->PushClipRect({edge, p.y}, q, true);
        drawText(text, sub);
        dl->PopClipRect();
    }
    if (e > 0.001f) {
        dl->PushClipRect(p, {edge, q.y}, true);
        drawText(hotText, hotSub);
        dl->PopClipRect();
    }
    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked && enabled;
}

void toast(std::string text, bool error) {
    if (text.empty()) return;
    for (Toast& t : g_toasts) {
        if (t.text == text) {
            t.born = ImGui::GetTime();
            return;
        }
    }
    g_toasts.push_back({std::move(text), error, ImGui::GetTime()});
    if (g_toasts.size() > 4) g_toasts.erase(g_toasts.begin());
}

void drawToasts(float top, float right) {
    const double now = ImGui::GetTime();
    std::erase_if(g_toasts, [&](const Toast& t) { return now - t.born > kToastLife; });
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float y = top;
    constexpr float kSize = 21.f, kPad = 16.f;
    for (const Toast& t : g_toasts) {
        const double age = now - t.born;
        const float in = static_cast<float>(std::min(age / 0.18, 1.0));
        const float out = static_cast<float>(std::clamp((kToastLife - age) / 0.4, 0.0, 1.0));
        const float slide = (1.f - (1.f - in) * (1.f - in)) * out;
        const ImVec2 ts = g_display->CalcTextSizeA(kSize, FLT_MAX, std::min(520.f, screen.x * 0.4f), t.text.c_str());
        const float w = ts.x + kPad * 2.f + 6.f, h = ts.y + kPad * 1.4f;
        const float x = screen.x - right - w * slide;
        const int a = static_cast<int>(out * 235.f);
        dl->AddRectFilled({x, y}, {x + w, y + h}, IM_COL32(11, 30, 58, a));
        dl->AddRectFilled({x, y}, {x + 6.f, y + h}, t.error ? IM_COL32(200, 16, 46, a) : IM_COL32(242, 194, 0, a));
        dl->AddText(g_display, kSize, {x + 6.f + kPad, y + kPad * 0.7f}, IM_COL32(244, 244, 239, a), t.text.c_str(), nullptr,
                    std::min(520.f, screen.x * 0.4f));
        y += (h + 10.f) * out;
    }
}

void heading(const char* text) {
    ImGui::Dummy({0.f, 12.f});
    ui::display(text, 24.f, ui::kPoster);
    ImGui::Dummy({0.f, 4.f});
}

bool bigButton(const char* text, ImVec2 size, bool enabled) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton(text, size);
    ImGui::EndDisabled();
    const bool hot = enabled && ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 fill = !enabled ? IM_COL32(242, 194, 0, 80) : ImGui::IsItemActive() ? IM_COL32(255, 214, 40, 255) : ui::kPoster;
    dl->AddRectFilled(p, {p.x + size.x, p.y + size.y}, fill);
    if (hot) dl->AddRect({p.x + 4.f, p.y + 4.f}, {p.x + size.x - 4.f, p.y + size.y - 4.f}, ui::kNavy, 0.f, 2.f);
    const float fs = size.y * 0.52f;
    const ImVec2 t = ui::displayFont()->CalcTextSizeA(fs, FLT_MAX, 0.f, text);
    dl->AddText(ui::displayFont(), fs, {p.x + (size.x - t.x) * 0.5f, p.y + (size.y - t.y) * 0.5f}, ui::kNavy, text);
    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked && enabled;
}

bool chip(const char* id, const char* symbol, float size) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, {size, size});
    const bool hot = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hot) dl->AddRectFilled(p, {p.x + size, p.y + size}, ui::kPoster);
    else dl->AddRect(p, {p.x + size, p.y + size}, IM_COL32(244, 244, 239, 60), 0.f, 1.f);
    const float fs = size * 0.7f;
    const ImVec2 t = ui::displayFont()->CalcTextSizeA(fs, FLT_MAX, 0.f, symbol);
    dl->AddText(ui::displayFont(), fs, {p.x + (size - t.x) * 0.5f, p.y + (size - t.y) * 0.5f}, hot ? ui::kNavy : ui::kSignWhite, symbol);
    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked;
}

bool tile(const char* text, float width, float height, bool on) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(text, {width, height});
    const bool hot = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, {p.x + width, p.y + height}, hot ? ui::kPoster : on ? IM_COL32(244, 244, 239, 30) : IM_COL32(11, 30, 58, 230));
    dl->AddRect(p, {p.x + width, p.y + height}, on ? ui::kPoster : IM_COL32(244, 244, 239, 60), 0.f, on ? 2.f : 1.f);
    const float fs = 21.f;
    const ImVec2 t = ui::displayFont()->CalcTextSizeA(fs, FLT_MAX, 0.f, text);
    dl->AddText(ui::displayFont(), fs, {p.x + (width - t.x) * 0.5f, p.y + (height - t.y) * 0.5f}, hot ? ui::kNavy : ui::kSignWhite, text);
    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked;
}

bool textLink(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    const bool hot = ImGui::IsItemHovered();
    if (hot) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine({a.x, b.y}, b, ui::kConcrete);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    return hot && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

void display(const char* text, float size, ImU32 color) {
    ImGui::PushFont(g_display, size);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void busyOverlay(const char* text, float fraction, const char* detail) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float time = static_cast<float>(ImGui::GetTime());
    dl->AddRectFilled({0.f, 0.f}, screen, IM_COL32(4, 10, 22, 190));
    const float w = std::min(620.f, screen.x * 0.6f), h = detail ? 148.f : 128.f;
    const ImVec2 c{screen.x * 0.5f, screen.y * 0.5f};
    const ImVec2 p0{c.x - w * 0.5f, c.y - h * 0.5f}, p1{c.x + w * 0.5f, c.y + h * 0.5f};
    dl->AddRectFilled({p0.x + 4.f, p0.y + 6.f}, {p1.x + 4.f, p1.y + 6.f}, IM_COL32(0, 0, 0, 110), 8.f);
    dl->AddRectFilled(p0, p1, kNavyDeep, 8.f);
    dl->AddRect(p0, p1, IM_COL32(154, 160, 166, 120), 8.f, 0.f);
    dl->AddRectFilled({p0.x, p0.y + 10.f}, {p0.x + 5.f, p1.y - 10.f}, kPoster, 2.f);
    const float pad = 30.f;
    ImFont* titleFont = ui::displayFont();
    dl->AddText(titleFont, 26.f, {p0.x + pad, p0.y + 18.f}, kSignWhite, text);
    if (detail) dl->AddText(ui::textFont(), 17.f, {p0.x + pad, p0.y + 52.f}, IM_COL32(170, 180, 195, 255), detail);
    const float barY = p1.y - 44.f, barH = 14.f;
    const ImVec2 b0{p0.x + pad, barY}, b1{p1.x - pad - (fraction >= 0.f ? 56.f : 0.f), barY + barH};
    const float bw = b1.x - b0.x;
    dl->AddRectFilled(b0, b1, IM_COL32(8, 20, 40, 255), barH * 0.5f);
    dl->AddRect(b0, b1, IM_COL32(60, 80, 112, 255), barH * 0.5f, 0.f);
    dl->PushClipRect({b0.x + 1.f, b0.y}, {b1.x - 1.f, b1.y}, true);
    if (fraction >= 0.f) {
        const float f = std::clamp(fraction, 0.f, 1.f);
        const ImVec2 f1{b0.x + std::max(barH, bw * f), b1.y};
        dl->AddRectFilled(b0, f1, kPoster, barH * 0.5f);
        for (float x = b0.x - 24.f + std::fmod(time * 28.f, 24.f); x < f1.x; x += 24.f) {
            dl->AddQuadFilled({x, b1.y}, {x + 10.f, b1.y}, {x + 22.f, b0.y}, {x + 12.f, b0.y}, IM_COL32(255, 228, 120, 130));
        }
        char pct[16];
        std::snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(f * 100.f + 0.5f));
        dl->PopClipRect();
        const ImVec2 ts = ui::textFont()->CalcTextSizeA(20.f, FLT_MAX, 0.f, pct);
        dl->AddText(ui::textFont(), 20.f, {p1.x - pad - ts.x, barY + barH * 0.5f - ts.y * 0.5f}, kSignWhite, pct);
    } else {
        const float seg = bw * 0.28f;
        const float t = 0.5f - 0.5f * std::cos(std::fmod(time * 0.9f, 2.f) * 3.14159265f);
        const float x0 = b0.x + (bw - seg) * t;
        dl->AddRectFilled({x0, b0.y}, {x0 + seg, b1.y}, kPoster, barH * 0.5f);
        dl->PopClipRect();
    }
}

} // namespace game::ui
