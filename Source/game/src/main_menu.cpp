#include "main_menu.hpp"

#include "ui_theme.hpp"

#include <algorithm>
#include <format>
#include <initializer_list>

namespace game {
namespace {

constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
constexpr float kLabelColumn = 270.f;
constexpr float kControlWidth = 380.f;

void dim(float alpha) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled({0.f, 0.f}, size, IM_COL32(0, 0, 0, static_cast<int>(alpha * 255.f)));
}

// Label on the left, the control (drawn by the caller with an empty "##" label) at a fixed column.
void label(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    ImGui::SameLine(kLabelColumn);
    ImGui::SetNextItemWidth(kControlWidth);
}

bool slider(const char* text, float* v, float lo, float hi, const char* format = "%.2f", ImGuiSliderFlags flags = 0) {
    label(text);
    ImGui::PushID(text);
    const bool changed = ImGui::SliderFloat("##v", v, lo, hi, format, flags);
    ImGui::PopID();
    return changed;
}

bool toggle(const char* text, bool* v) {
    ImGui::PushID(text);
    const bool changed = ImGui::Checkbox("##v", v);
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (ImGui::IsItemClicked()) {
        *v = !*v;
        ImGui::PopID();
        return true;
    }
    ImGui::PopID();
    return changed;
}

void drawKeys() {
    struct Key {
        const char* keys;
        const char* action;
    };
    struct Group {
        const char* name;
        std::initializer_list<Key> keys;
    };
    static const Group kGroups[] = {
        {"Jazda",
         {{"Strzałka w górę / w dół", "Nastawnik"},
          {"PgUp / PgDn", "Nawrotnik"},
          {"Strzałka w lewo / w prawo", "Kran hamulca zespolonego"},
          {"Backspace", "Hamowanie nagłe"},
          {"[ / ]", "Hamulec dodatkowy"},
          {"O", "Odluźniacz"},
          {"X", "Piasecznica"},
          {"Spacja", "Czuwak"},
          {"H / J", "Syrena niska / wysoka"},
          {"L", "Światła"},
          {"T", "Przełóż zwrotnicę przed pociągiem"}},
        },
        {"Klawiatura numeryczna",
         {{"Num 9 / Num 3", "Kran: luzowanie / hamowanie"},
          {"Num 6", "Kran: jazda"},
          {"Num 7 / Num 1", "Hamulec dodatkowy"},
          {"Num 4", "Odluźniacz"},
          {"Num + / Num -", "Nastawnik"},
          {"Num 0", "Piasecznica"}},
        },
        {"Kamera i widok",
         {{"C", "Kamera: za pociągiem, kabina, wolna"},
          {"W A S D, Q E", "Ruch kamery wolnej"},
          {"Shift", "Szybciej"},
          {"M", "Mapa"},
          {"N", "Numery torów"},
          {"P", "Wstrzymaj symulację"},
          {"Esc", "Pauza"}},
        },
        {"Dla zaawansowanych",
         {{"Tab", "Edytor stacji"},
          {"F1 / F2 / F3", "Okna debug"},
          {"F10", "Ukryj cały interfejs"}},
        },
    };
    for (const Group& g : kGroups) {
        ImGui::Dummy({0.f, 6.f});
        ui::display(g.name, 22.f, ui::kPoster);
        ImGui::Dummy({0.f, 2.f});
        for (const Key& k : g.keys) {
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kSignWhite);
            ImGui::TextUnformatted(k.keys);
            ImGui::PopStyleColor();
            ImGui::SameLine(kLabelColumn);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
            ImGui::TextUnformatted(k.action);
            ImGui::PopStyleColor();
        }
    }
}

} // namespace

bool MainMenu::drawSettings(SettingsState& s, float left) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const ImVec2 size{std::min(780.f, screen.x - left - 40.f), std::min(660.f, screen.y - 40.f)};
    ImGui::SetNextWindowPos({left + (screen.x - left) * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize(size);
    bool changed = false;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
    if (ImGui::Begin("##settings", nullptr, kPanel)) {
        ui::display("Ustawienia", 40.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 4.f});
        static constexpr const char* kTabs[] = {"Obraz", "Wygląd", "Dym", "Dźwięk", "Klawisze"};
        if (ImGui::BeginTabBar("##tabs")) {
            for (const int i : {0, 1, 3, 4}) {
                ImGui::PushFont(ui::displayFont(), 21.f);
                const bool open = ImGui::BeginTabItem(kTabs[i]);
                ImGui::PopFont();
                if (open) {
                    if (m_tab != i) m_confirmReset = false;
                    m_tab = i;
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        const float footer = 64.f;
        ImGui::BeginChild("##page", {0.f, -footer}, ImGuiChildFlags_None);
        ImGui::Dummy({0.f, 6.f});
        te::render::LookSettings& l = s.look;
        if (m_tab == 0) {
            static constexpr const char* kQuality[] = {"Niska", "Średnia", "Wysoka", "Bardzo wysoka"};
            label("Jakość");
            if (ImGui::BeginCombo("##quality", kQuality[std::clamp(s.quality, 0, 3)])) {
                for (int i = 0; i < 4; ++i) {
                    if (ImGui::Selectable(kQuality[i], i == s.quality)) {
                        s.quality = i;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            label("Limit klatek");
            changed |= ImGui::SliderInt("##fps", &s.fpsLimit, 0, 500, s.fpsLimit == 0 ? "bez limitu" : "%d kl./s");
            int lines = static_cast<int>(l.lines);
            label("Rozdzielczość pionowa");
            if (ImGui::SliderInt("##lines", &lines, 0, 1080, lines == 0 ? "pełna" : "%d linii")) {
                l.lines = static_cast<te::u32>(lines);
                changed = true;
            }
            ImGui::Dummy({0.f, 4.f});
            changed |= slider("Zasięg drzew", &s.treeDistance, 300.f, 4000.f, "%.0f m");
            changed |= toggle("Pełny ekran (F11)", &s.fullscreen);
            changed |= toggle("Synchronizacja pionowa", &s.vsync);
            changed |= toggle("Wygładzanie krawędzi", &l.fxaa);
        } else if (m_tab == 1) {
            changed |= toggle("Drżące wierzchołki", &l.vertexSnap);
            changed |= toggle("Ostre tekstury", &l.nearestTextures);
            ImGui::Dummy({0.f, 4.f});
            changed |= slider("Liczba odcieni", &l.colorLevels, 0.f, 256.f, l.colorLevels < 1.f ? "bez limitu" : "%.0f");
            changed |= slider("Dithering", &l.dither, 0.f, 2.f);
            changed |= slider("Ekspozycja", &l.exposure, 0.3f, 2.f);
            changed |= slider("Nasycenie", &l.saturation, 0.f, 1.5f);
            changed |= slider("Ciepło barw", &l.warmth, 0.f, 1.f);
            changed |= slider("Słońce", &l.sun, 0.f, 2.f);
            changed |= slider("Światło otoczenia", &l.ambient, 0.f, 2.f);
            changed |= slider("Promienie słońca", &l.sunRays, 0.f, 2.f);
            changed |= slider("Poświata", &l.bloom, 0.f, 1.5f);
            changed |= slider("Próg poświaty", &l.bloomThreshold, 0.2f, 3.f);
            float haze = l.haze * 1000.f;
            if (slider("Mgła", &haze, 0.f, 2.f)) {
                l.haze = haze / 1000.f;
                changed = true;
            }
            label("Niebo");
            const char* skyName = s.sky >= 0 && s.sky < static_cast<int>(s.skies.size()) ? s.skies[static_cast<size_t>(s.sky)].c_str() : "jednolite";
            if (ImGui::BeginCombo("##sky", skyName)) {
                if (ImGui::Selectable("jednolite", s.sky < 0)) {
                    s.sky = -1;
                    changed = true;
                }
                for (int i = 0; i < static_cast<int>(s.skies.size()); ++i) {
                    if (ImGui::Selectable(s.skies[static_cast<size_t>(i)].c_str(), i == s.sky)) {
                        s.sky = i;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            changed |= slider("Obrót nieba", &s.skyTurn, -180.f, 180.f, "%.0f°");
        } else if (m_tab == 2) {
            SmokeSettings& m = s.smoke;
            changed |= slider("Gęstość", &m.density, 0.f, 4.f);
            changed |= slider("Krycie", &m.opacity, 0.f, 1.f);
            changed |= slider("Wielkość kłębów", &m.size, 0.2f, 4.f);
            changed |= slider("Czerń", &m.darkness, 0.3f, 4.f);
            changed |= slider("Wznoszenie", &m.rise, 0.f, 3.f);
            changed |= slider("Czas życia", &m.life, 0.2f, 4.f);
            changed |= slider("Zimny dym", &m.cold, 0.f, 2.f);
        } else if (m_tab == 3) {
            auto percent = [&](const char* text, float* v) {
                int value = static_cast<int>(*v * 100.f + 0.5f);
                label(text);
                ImGui::PushID(text);
                if (ImGui::SliderInt("##v", &value, 0, 100, "%d%%")) {
                    *v = static_cast<float>(value) / 100.f;
                    changed = true;
                }
                ImGui::PopID();
            };
            percent("Głośność ogólna", &s.volume);
            percent("Pociąg", &s.trainVolume);
            percent("Otoczenie", &s.ambientVolume);
        } else {
            drawKeys();
        }
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::Dummy({0.f, 2.f});
        ImGui::PushFont(ui::displayFont(), 21.f);
        if (m_tab == 4) {
            ImGui::Dummy({1.f, 38.f});
        } else if (!m_confirmReset) {
            if (ImGui::Button("Przywróć domyślne", {200.f, 38.f})) m_confirmReset = true;
        } else {
            if (ImGui::Button("Tak, przywróć", {150.f, 38.f})) {
                const SettingsState d;
                if (m_tab == 0) {
                    s.quality = d.quality;
                    s.fpsLimit = d.fpsLimit;
                    s.vsync = d.vsync;
                    s.fullscreen = d.fullscreen;
                    l.fxaa = d.look.fxaa;
                    l.lines = d.look.lines;
                } else if (m_tab == 1) {
                    const bool fxaa = l.fxaa;
                    const te::u32 lines = l.lines;
                    l = d.look;
                    l.fxaa = fxaa;
                    l.lines = lines;
                    s.skyTurn = d.skyTurn;
                } else if (m_tab == 2) {
                    s.smoke = d.smoke;
                } else {
                    s.volume = d.volume;
                    s.ambientVolume = d.ambientVolume;
                    s.trainVolume = d.trainVolume;
                }
                changed = true;
                m_confirmReset = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("Anuluj", {110.f, 38.f})) m_confirmReset = false;
        }
        ImGui::SameLine(ImGui::GetWindowWidth() - 28.f - 160.f);
        if (ImGui::Button("Zamknij", {160.f, 38.f}) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            m_settings = false;
            m_confirmReset = false;
        }
        ImGui::PopFont();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return changed;
}

MenuAction MainMenu::drawMain(const MenuInfo& info, SettingsState& settings, bool& settingsChanged) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    MenuAction action = MenuAction::None;
    constexpr float kWidth = 460.f;
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({kWidth, screen.y});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kPoster);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
    if (ImGui::Begin("##main_menu", nullptr, kPanel | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        constexpr float kInset = 36.f;
        ImGui::SetCursorPos({kInset, 34.f});
        ui::display("785", 132.f, ui::kNavy);
        ImGui::SetCursorPosX(kInset + 4.f);
        ImGui::PushFont(ui::displayFont(), 22.f);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(18, 48, 90, 170));
        ImGui::TextUnformatted("wersja alfa");
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 40.f);
        const float w = kWidth - kInset;
        ImGui::BeginDisabled(m_settings || m_saves || m_tools);
        auto row = [&](const char* text, const char* detail, ui::RowStyle style, bool enabled) {
            ImGui::SetCursorPosX(kInset - 16.f);
            return ui::menuRow(text, detail, w, style, enabled);
        };
        const ImVec2 top = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine({top.x + kInset - 16.f, top.y}, {top.x + kWidth, top.y}, IM_COL32(18, 48, 90, 70));
        if (row("Jedź dalej", info.lastJourney.c_str(), ui::RowStyle::Poster, info.canPlay)) action = MenuAction::Play;
        if (row("Nowa jazda", nullptr, ui::RowStyle::Poster, true)) action = MenuAction::Choose;
        if (row("Wczytaj grę", nullptr, ui::RowStyle::Poster, !info.saves.empty())) m_saves = true;
        if (row("Lokomotywownia", nullptr, ui::RowStyle::Poster, true)) action = MenuAction::Depot;
        if (row("Narzędzia", nullptr, ui::RowStyle::Poster, true)) m_tools = true;
        if (row("Ustawienia", nullptr, ui::RowStyle::Poster, true)) m_settings = true;
        ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + 24.f, screen.y - 48.f - 36.f));
        if (row("Wyjdź z gry", nullptr, ui::RowStyle::Danger, true)) action = MenuAction::Quit;
        ImGui::EndDisabled();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    settingsChanged = false;
    if (m_settings) {
        dim(0.35f);
        settingsChanged = drawSettings(settings, kWidth);
    } else if (m_saves) {
        dim(0.35f);
        drawSaves(info, kWidth, action);
    } else if (m_tools) {
        dim(0.35f);
        drawTools(kWidth, action);
    }
    return action;
}

bool MainMenu::drawSaves(const MenuInfo& info, float left, MenuAction& action) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const ImVec2 size{std::min(640.f, screen.x - left - 40.f), std::min(620.f, screen.y - 40.f)};
    ImGui::SetNextWindowPos({left + (screen.x - left) * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize(size);
    if (ImGui::Begin("##saves", nullptr, kPanel)) {
        ui::display("Wczytaj grę", 40.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 8.f});
        ImGui::BeginChild("##list", {0.f, -64.f}, ImGuiChildFlags_None);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
        const float w = ImGui::GetContentRegionAvail().x;
        for (int i = 0; i < static_cast<int>(info.saves.size()); ++i) {
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ui::menuRow(info.saves[static_cast<std::size_t>(i)].c_str(), nullptr, w - 44.f, ui::RowStyle::Panel, true)) {
                m_pickedSave = i;
                action = MenuAction::LoadSave;
                m_saves = false;
            }
            const ImVec2 after = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos({p.x + w - 36.f, p.y + 12.f});
            if (ui::chip("##del", "×")) {
                m_pickedSave = i;
                action = MenuAction::DeleteSave;
            }
            ImGui::SetCursorScreenPos(after);
            ImGui::Dummy({0.f, 0.f});
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::Dummy({0.f, 2.f});
        ImGui::PushFont(ui::displayFont(), 21.f);
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 28.f - 160.f);
        if (ImGui::Button("Zamknij", {160.f, 38.f}) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) m_saves = false;
        ImGui::PopFont();
        if (info.saves.empty()) m_saves = false;
    }
    ImGui::End();
    return m_saves;
}

void MainMenu::drawTools(float left, MenuAction& action) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const ImVec2 size{std::min(640.f, screen.x - left - 40.f), std::min(520.f, screen.y - 40.f)};
    ImGui::SetNextWindowPos({left + (screen.x - left) * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize(size);
    if (ImGui::Begin("##tools", nullptr, kPanel)) {
        ui::display("Narzędzia", 40.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 8.f});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
        const float w = ImGui::GetContentRegionAvail().x;
        const std::pair<const char*, const char*> rows[] = {{"Edytor stacji", "tory, zwrotnice, perony, scenerie"},
                                                            {"Generator stacji", "nowa stacja z OpenStreetMap"},
                                                            {"Kreator światów", "stacje połączone w jeden świat"},
                                                            {"Import pojazdu", "model E3D z MaSzyny"}};
        const MenuAction actions[] = {MenuAction::Editor, MenuAction::Generator, MenuAction::WorldCreator, MenuAction::Import};
        for (int i = 0; i < 4; ++i) {
            if (ui::menuRow(rows[i].first, rows[i].second, w, ui::RowStyle::Panel, true)) {
                action = actions[i];
                m_tools = false;
            }
        }
        ImGui::PopStyleVar();
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 92.f);
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
        ImGui::TextWrapped("Dane map: © współtwórcy OpenStreetMap, licencja ODbL (openstreetmap.org/copyright)");
        ImGui::PopStyleColor();
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 64.f);
        ImGui::Separator();
        ImGui::Dummy({0.f, 2.f});
        ImGui::PushFont(ui::displayFont(), 21.f);
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 28.f - 160.f);
        if (ImGui::Button("Zamknij", {160.f, 38.f}) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) m_tools = false;
        ImGui::PopFont();
    }
    ImGui::End();
}

void MainMenu::drawLoading(const std::string& station, float progress) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled({0.f, 0.f}, screen, ui::kNavyDeep);
    const float size = std::clamp(screen.y * 0.075f, 40.f, 96.f);
    const ImVec2 text = ui::displayFont()->CalcTextSizeA(size, FLT_MAX, 0.f, station.c_str());
    const ImVec2 pad{size * 0.7f, size * 0.38f};
    const ImVec2 c{screen.x * 0.5f, screen.y * 0.46f};
    const ImVec2 a{c.x - text.x * 0.5f - pad.x, c.y - text.y * 0.5f - pad.y};
    const ImVec2 b{c.x + text.x * 0.5f + pad.x, c.y + text.y * 0.5f + pad.y};
    dl->AddRectFilled(a, b, ui::kNavy);
    const float inset = size * 0.12f;
    dl->AddRect({a.x + inset, a.y + inset}, {b.x - inset, b.y - inset}, ui::kSignWhite, 0.f, std::max(2.f, size * 0.05f));
    dl->AddText(ui::displayFont(), size, {c.x - text.x * 0.5f, c.y - text.y * 0.5f}, ui::kSignWhite, station.c_str());
    const char* loading = "Ładowanie…";
    const ImVec2 lt = ui::textFont()->CalcTextSizeA(22.f, FLT_MAX, 0.f, loading);
    dl->AddText(ui::textFont(), 22.f, {c.x - lt.x * 0.5f, b.y + size * 0.6f}, ui::kConcrete, loading);
    if (progress >= 0.f) {
        const float w = std::min(520.f, screen.x * 0.5f), y = b.y + size * 0.6f + 44.f;
        const ImVec2 p0{c.x - w * 0.5f, y}, p1{c.x + w * 0.5f, y + 10.f};
        dl->AddRectFilled(p0, p1, ui::kNavy);
        dl->AddRectFilled(p0, {p0.x + w * std::clamp(progress, 0.f, 1.f), p1.y}, ui::kPoster);
    }
}

MenuAction MainMenu::drawPause(SettingsState& settings, bool& settingsChanged) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    MenuAction action = MenuAction::None;
    dim(0.5f);
    settingsChanged = false;
    if (m_settings) {
        settingsChanged = drawSettings(settings, 0.f);
        return action;
    }
    constexpr float kWidth = 400.f;
    ImGui::SetNextWindowPos({screen.x * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({kWidth, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 24.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
    if (ImGui::Begin("##pause", nullptr, kPanel)) {
        ImGui::SetCursorPosX(28.f);
        ui::display("Pauza", 46.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 16.f});
        const ImVec2 top = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(top, {top.x + kWidth, top.y}, IM_COL32(244, 244, 239, 28));
        auto row = [&](const char* text) {
            ImGui::SetCursorPosX(12.f);
            return ui::menuRow(text, nullptr, kWidth - 24.f, ui::RowStyle::Panel, true);
        };
        if (row("Wróć do jazdy")) action = MenuAction::Resume;
        if (row("Zapisz grę")) action = MenuAction::Save;
        if (row("Ustawienia")) m_settings = true;
        if (row("Wyjdź do menu")) action = MenuAction::BackToMenu;
        if (row("Wyjdź z gry")) action = MenuAction::Quit;
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return action;
}

} // namespace game
