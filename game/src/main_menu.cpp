#include "main_menu.hpp"

#include "ui_theme.hpp"

#include <imgui.h>

namespace game {
namespace {

constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
constexpr ImU32 kAccent = IM_COL32(240, 192, 40, 255);

void dim(float alpha) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled({0.f, 0.f}, size, IM_COL32(0, 0, 0, static_cast<int>(alpha * 255.f)));
}

void accentLine(float width) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + width, p.y + 3.f}, kAccent);
    ImGui::Dummy({width, 6.f});
}

} // namespace

bool MainMenu::drawSettings(PlayerSettings& s) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({screen.x * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({460.f, 0.f});
    bool changed = false;
    if (ImGui::Begin("Ustawienia", nullptr, kPanel)) {
        ui::heading("Ustawienia", 30.f);
        accentLine(420.f);
        ImGui::SeparatorText("Obraz");
        changed |= ImGui::Checkbox("Synchronizacja pionowa (VSync)", &s.vsync);
        ImGui::SetNextItemWidth(220.f);
        changed |= ImGui::SliderInt("Limit FPS", &s.fpsLimit, 0, 500, s.fpsLimit == 0 ? "bez limitu" : "%d");
        changed |= ImGui::Checkbox("Drżące wierzchołki (PS1)", &s.vertexSnap);
        changed |= ImGui::Checkbox("Ostre tekstury bez filtrowania (PS1)", &s.nearestTextures);
        changed |= ImGui::Checkbox("Wygładzanie krawędzi (FXAA)", &s.fxaa);
        ImGui::SeparatorText("Dźwięk");
        int volume = static_cast<int>(s.volume * 100.f + 0.5f);
        ImGui::SetNextItemWidth(220.f);
        if (ImGui::SliderInt("Głośność", &volume, 0, 100, "%d%%")) {
            s.volume = static_cast<float>(volume) / 100.f;
            changed = true;
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Więcej (wygląd, dym, niebo): okno debug F1");
        ImGui::Spacing();
        if (ui::menuButton("Zamknij", 420.f) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) m_settings = false;
    }
    ImGui::End();
    return changed;
}

MenuAction MainMenu::drawMain(const MenuInfo& info, PlayerSettings& settings, bool& settingsChanged) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    MenuAction action = MenuAction::None;
    dim(0.15f);
    constexpr float kWidth = 440.f;
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({kWidth, screen.y});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(14, 15, 17, 225));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {40.f, 48.f});
    if (ImGui::Begin("##main_menu", nullptr, kPanel | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        const float w = kWidth - 80.f;
        ImGui::PushFont(ui::boldFont(), 104.f);
        ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
        ImGui::TextUnformatted("785");
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::TextDisabled("symulator kolei  ·  wersja alfa");
        accentLine(w);
        ImGui::Dummy({0.f, 24.f});
        ImGui::BeginDisabled(m_settings);
        if (ui::menuButton("Graj", w, info.canPlay)) action = MenuAction::Play;
        if (info.lastStation.empty()) {
            ImGui::TextDisabled("brak ostatniej jazdy: wybierz stację i skład");
        } else {
            ImGui::TextDisabled("%s  ·  %s", info.lastStation.c_str(), info.lastConsist.c_str());
        }
        ImGui::Dummy({0.f, 6.f});
        if (ui::menuButton("Wybierz stację i skład", w)) action = MenuAction::Choose;
        if (ui::menuButton("Lokomotywownia", w)) action = MenuAction::Depot;
        ImGui::Dummy({0.f, 10.f});
        if (ui::menuButton("Edytor stacji", w)) action = MenuAction::Editor;
        if (ui::menuButton("Generator stacji z OSM", w)) action = MenuAction::Generator;
        ImGui::Dummy({0.f, 10.f});
        if (ui::menuButton("Ustawienia", w)) m_settings = true;
        if (ui::menuButton("Wyjście", w)) action = MenuAction::Quit;
        ImGui::EndDisabled();
        ImGui::SetCursorPosY(screen.y - 48.f - ImGui::GetTextLineHeightWithSpacing() * 2.f);
        if (info.loading) ImGui::TextDisabled("ładowanie widoku stacji…");
        else ImGui::TextDisabled("F1 okno debug  ·  F10 bez interfejsu");
        ImGui::TextDisabled("alfa 2026-12");
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    settingsChanged = m_settings && drawSettings(settings);
    return action;
}

MenuAction MainMenu::drawPause(PlayerSettings& settings, bool& settingsChanged) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    MenuAction action = MenuAction::None;
    dim(0.45f);
    settingsChanged = false;
    if (m_settings) {
        settingsChanged = drawSettings(settings);
        return action;
    }
    ImGui::SetNextWindowPos({screen.x * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({380.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {30.f, 26.f});
    if (ImGui::Begin("##pause", nullptr, kPanel)) {
        const float w = 320.f;
        ui::heading("Pauza", 34.f);
        accentLine(w);
        ImGui::Dummy({0.f, 8.f});
        if (ui::menuButton("Wznów", w)) action = MenuAction::Resume;
        if (ui::menuButton("Ustawienia", w)) m_settings = true;
        if (ui::menuButton("Wróć do menu", w)) action = MenuAction::BackToMenu;
        if (ui::menuButton("Wyjście z gry", w)) action = MenuAction::Quit;
        ImGui::Dummy({0.f, 4.f});
        ImGui::TextDisabled("Esc: wznów");
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return action;
}

} // namespace game
