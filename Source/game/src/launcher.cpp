#include "launcher.hpp"

#include "te/rail/supported_gauges.hpp"
#include "te/world/station_file.hpp"

#include <glm/common.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <format>

namespace game {
namespace {

constexpr ImU32 kTrackColor = IM_COL32(150, 150, 150, 255);
constexpr ImU32 kHoverColor = IM_COL32(255, 220, 60, 255);
constexpr ImU32 kLocoColor = IM_COL32(230, 80, 60, 255);
constexpr ImU32 kWagonColor = IM_COL32(80, 150, 230, 255);
constexpr ImU32 kSelectedColor = IM_COL32(255, 255, 255, 255);

glm::dvec2 xz(const glm::dvec3& p) { return {p.x, p.z}; }

} // namespace

void Launcher::setStations(std::vector<LauncherStation> stations) {
    m_stations = std::move(stations);
    if (!m_trackLoaded && !m_stations.empty()) selectStation(m_scenario.station.empty() ? m_stations.front().stem : m_scenario.station);
}

void Launcher::setScenario(te::world::Scenario scenario) {
    m_scenario = std::move(scenario);
    m_selected = -1;
    m_trackLoaded = false;
    if (!m_stations.empty()) {
        auto consists = m_scenario.consists;
        const std::string wanted = m_scenario.station;
        selectStation(wanted.empty() ? m_stations.front().stem : wanted);
        if (m_scenario.station == wanted) m_scenario.consists = std::move(consists);
        rebuildPlaced();
    }
}

void Launcher::setConfigDir(std::filesystem::path dir) {
    m_configDir = std::move(dir);
    refreshConfigs();
}

void Launcher::refreshConfigs() {
    m_configs.clear();
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(m_configDir, ec)) {
        if (e.is_regular_file(ec) && e.path().extension() == ".scn") m_configs.push_back(e.path().stem().string());
    }
    std::sort(m_configs.begin(), m_configs.end());
    if (m_configSelected >= static_cast<int>(m_configs.size())) m_configSelected = -1;
}

void Launcher::drawConfigs() {
    ImGui::SeparatorText("Konfiguracje");
    if (m_configDir.empty()) return;
    ImGui::SetNextItemWidth(220.f);
    ImGui::InputTextWithHint("##cfgname", "nazwa", m_configName.data(), m_configName.size());
    ImGui::SameLine();
    std::string name(m_configName.data());
    for (char& c : name) {
        const auto u = static_cast<unsigned char>(c);
        if (c == ' ') c = '_';
        else if (!(std::isalnum(u) || c == '-' || c == '_' || u >= 0x80)) c = '_';
    }
    ImGui::BeginDisabled(name.empty() || !m_trackLoaded);
    if (ImGui::Button("Zapisz")) {
        std::error_code ec;
        std::filesystem::create_directories(m_configDir, ec);
        const auto path = m_configDir / (name + ".scn");
        const auto r = te::world::saveScenarioFile(path, m_scenario);
        m_message = r ? std::format("Zapisano konfiguracje {}.", name) : r.error().message;
        refreshConfigs();
        const auto it = std::find(m_configs.begin(), m_configs.end(), name);
        m_configSelected = it != m_configs.end() ? static_cast<int>(it - m_configs.begin()) : -1;
    }
    ImGui::EndDisabled();
    if (m_configs.empty()) {
        ImGui::TextDisabled("Brak zapisanych.");
        return;
    }
    ImGui::SetNextItemWidth(220.f);
    const char* preview = m_configSelected >= 0 ? m_configs[static_cast<std::size_t>(m_configSelected)].c_str() : "(wybierz)";
    if (ImGui::BeginCombo("##cfglist", preview)) {
        for (std::size_t i = 0; i < m_configs.size(); ++i) {
            if (ImGui::Selectable(m_configs[i].c_str(), static_cast<int>(i) == m_configSelected)) m_configSelected = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_configSelected < 0);
    if (ImGui::Button("Wczytaj")) {
        const std::string& cfg = m_configs[static_cast<std::size_t>(m_configSelected)];
        auto sc = te::world::loadScenarioFile(m_configDir / (cfg + ".scn"));
        if (!sc) {
            m_message = sc.error().message;
        } else if (std::none_of(m_stations.begin(), m_stations.end(), [&](const LauncherStation& st) { return st.stem == sc.value().station; })) {
            m_message = std::format("Konfiguracja {}: nie ma stacji {}.", cfg, sc.value().station);
        } else {
            setScenario(std::move(sc).value());
            std::snprintf(m_configName.data(), m_configName.size(), "%s", cfg.c_str());
            const auto bad = std::count_if(m_placed.begin(), m_placed.end(), [](const PlacedView& p) { return !p.error.empty(); });
            m_message = bad ? std::format("Wczytano {}; {} sklad(y) nie pasuja juz do torow (stacja sie zmienila?).", cfg, bad)
                            : std::format("Wczytano konfiguracje {}.", cfg);
        }
    }
    ImGui::EndDisabled();
}

void Launcher::selectStation(const std::string& stem) {
    const auto it = std::find_if(m_stations.begin(), m_stations.end(), [&](const LauncherStation& s) { return s.stem == stem; });
    const LauncherStation& st = it != m_stations.end() ? *it : m_stations.front();
    m_scenario.station = st.stem;
    m_scenario.consists.clear();
    m_placed.clear();
    m_selected = -1;
    m_lines.clear();
    m_trackLoaded = false;
    auto file = te::world::loadStationFile(st.file);
    if (!file) {
        m_loadError = file.error().message;
        return;
    }
    m_loadError.clear();
    m_track = std::move(file.value().net);
    m_trackLoaded = true;
    glm::dvec2 lo{1e30}, hi{-1e30};
    for (const te::rail::TrackSegment& seg : m_track.segments()) {
        auto& line = m_lines.emplace_back();
        const double len = seg.curve.length();
        const int n = seg.curve.isStraight() ? 1 : std::max(2, static_cast<int>(len / 4.0));
        for (int i = 0; i <= n; ++i) {
            const glm::dvec2 p = xz(seg.curve.position(len * i / n));
            line.push_back(p);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    }
    if (m_lines.empty()) return;
    m_center = (lo + hi) * 0.5;
    const glm::dvec2 extent = glm::max(hi - lo, glm::dvec2(50.0));
    m_scale = std::min((m_mapSize.x - 40.0) / extent.x, (m_mapSize.y - 40.0) / extent.y);
    if (!(m_scale > 0.0)) m_scale = 1.0;
}

double Launcher::gauge() const {
    return m_trackLoaded && !m_track.segments().empty() ? m_track.segment(0).gauge : 1.435;
}

namespace {
// Arrow at the front of a consist: tip `ahead` pixels past the front end, along back -> front.
void drawFrontArrow(ImDrawList* dl, glm::vec2 front, glm::vec2 back, ImU32 color) {
    glm::vec2 d = front - back;
    if (glm::length(d) < 1e-3f) return;
    d = glm::normalize(d);
    const glm::vec2 side(-d.y, d.x);
    const glm::vec2 tip = front + d * 16.f;
    const glm::vec2 base = front + d * 3.f;
    dl->AddTriangleFilled({tip.x, tip.y}, {base.x + side.x * 7.f, base.y + side.y * 7.f}, {base.x - side.x * 7.f, base.y - side.y * 7.f},
                          color);
}
} // namespace

Launcher::PlacedView Launcher::layout(const te::world::ScenarioConsist& c) const {
    PlacedView view;
    if (!m_vehicles || c.front.segment >= m_track.segments().size()) {
        view.error = "zly tor";
        return view;
    }
    te::rail::TrackPosition pos = c.front;
    double previous = 0.0;
    for (std::size_t i = 0; i < c.vehicles.size(); ++i) {
        const auto it = m_vehicles->find(c.vehicles[i]);
        if (it == m_vehicles->end()) {
            view.error = "nieznany pojazd " + c.vehicles[i];
            return view;
        }
        const te::dyn::VehicleDef& def = it->second;
        if (std::abs(def.gauge - m_track.segment(c.front.segment).gauge) > 0.01) {
            view.error = c.vehicles[i] + ": inny rozstaw niz tor";
            return view;
        }
        if (i > 0) {
            const auto r = m_track.advance(pos, -(previous + def.length) * 0.5);
            if (r.blocked) {
                view.error = "sklad nie miesci sie na torze";
                return view;
            }
            pos = r.position;
        }
        const auto front = m_track.advance(pos, def.length * 0.5);
        const auto back = m_track.advance(pos, -def.length * 0.5);
        if (front.blocked || back.blocked) {
            view.error = "sklad nie miesci sie na torze";
            return view;
        }
        view.vehicles.push_back({xz(m_track.worldPosition(front.position)), xz(m_track.worldPosition(back.position)), def.powered()});
        view.intervals.push_back({pos.segment, {pos.s - def.length * 0.5, pos.s + def.length * 0.5}});
        previous = def.length;
    }
    return view;
}

std::string Launcher::validate(const te::world::ScenarioConsist& c, std::size_t ignore) const {
    if (c.vehicles.empty()) return "pusty sklad";
    if (!te::rail::isSupportedGauge(m_track.segment(c.front.segment).gauge)) return "nieobslugiwany rozstaw toru";
    const PlacedView view = layout(c);
    if (!view.error.empty()) return view.error;
    for (std::size_t k = 0; k < m_placed.size(); ++k) {
        if (k == ignore) continue;
        for (const auto& [sa, a] : view.intervals) {
            for (const auto& [sb, b] : m_placed[k].intervals) {
                if (sa == sb && a.x < b.y && b.x < a.y) return std::format("nachodzi na sklad {}", k + 1);
            }
        }
    }
    return {};
}

void Launcher::rebuildPlaced() {
    m_placed.clear();
    for (const te::world::ScenarioConsist& c : m_scenario.consists) m_placed.push_back(layout(c));
}

bool Launcher::draw(float width, float height) {
    bool play = false;
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("Launcher", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::BeginChild("left", {420.f, 0.f}, ImGuiChildFlags_Borders);
    ImGui::TextUnformatted("785: launcher (tymczasowy)");
    drawConfigs();
    drawStationList();
    drawLibrary();
    drawConsistBuilder();
    drawPlacedList();
    ImGui::Separator();
    const bool hasLoco = std::any_of(m_placed.begin(), m_placed.end(), [](const PlacedView& p) {
        return p.error.empty() && std::any_of(p.vehicles.begin(), p.vehicles.end(), [](const VehicleSpan& v) { return v.powered; });
    });
    const bool allValid = std::all_of(m_placed.begin(), m_placed.end(), [](const PlacedView& p) { return p.error.empty(); });
    ImGui::Checkbox("Bez gracza (same stojace sklady, swobodna kamera)", &m_scenario.noPlayer);
    ImGui::BeginDisabled(!m_trackLoaded || (!hasLoco && !m_scenario.noPlayer) || !allValid || m_placed.empty());
    if (ImGui::Button("Graj", {200.f, 40.f})) play = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Wyjdz", {100.f, 40.f})) m_quit = true;
    if (ImGui::Button("Edytor", {200.f, 30.f})) m_tool = 1;
    ImGui::SameLine();
    if (ImGui::Button("Generator", {100.f, 30.f})) m_tool = 2;
    if (ImGui::Button("Importuj E3D", {200.f, 30.f})) m_import.open();
    ImGui::SameLine();
    if (ImGui::Button("Lokomotywownia", {100.f, 30.f})) m_depot = true;
    if (!hasLoco && !m_scenario.noPlayer) ImGui::TextDisabled("Postaw sklad z lokomotywa, zeby grac.");
    if (!m_message.empty()) ImGui::TextWrapped("%s", m_message.c_str());
    ImGui::EndChild();
    ImGui::SameLine();
    drawMap();
    ImGui::End();
    m_import.draw();
    if (play) {
        const bool anyPlayer = std::any_of(m_scenario.consists.begin(), m_scenario.consists.end(),
                                           [](const te::world::ScenarioConsist& c) { return c.player; });
        if (!anyPlayer && !m_scenario.noPlayer) {
            for (std::size_t i = 0; i < m_placed.size(); ++i) {
                if (std::any_of(m_placed[i].vehicles.begin(), m_placed[i].vehicles.end(), [](const VehicleSpan& v) { return v.powered; })) {
                    m_scenario.consists[i].player = true;
                    break;
                }
            }
        }
    }
    return play;
}

void Launcher::drawStationList() {
    ImGui::SeparatorText("Mapa");
    const auto current = std::find_if(m_stations.begin(), m_stations.end(),
                                      [&](const LauncherStation& s) { return s.stem == m_scenario.station; });
    if (ImGui::BeginCombo("##station", current != m_stations.end() ? current->name.c_str() : "(brak stacji)")) {
        for (const LauncherStation& s : m_stations) {
            if (ImGui::Selectable(s.name.c_str(), current != m_stations.end() && s.stem == current->stem) &&
                s.stem != m_scenario.station) {
                selectStation(s.stem);
            }
        }
        ImGui::EndCombo();
    }
    if (m_stations.empty()) ImGui::TextWrapped("Brak stacji w assets/mods/stations.");
    if (!m_loadError.empty()) ImGui::TextWrapped("Blad: %s", m_loadError.c_str());
}

void Launcher::drawLibrary() {
    ImGui::SeparatorText("Tabor");
    if (!m_vehicles) return;
    const double g = gauge();
    for (int pass = 0; pass < 2; ++pass) {
        const bool locos = pass == 0;
        ImGui::TextDisabled(locos ? "Lokomotywy" : "Wagony");
        ImGui::PushID(pass);
        for (const auto& [id, def] : *m_vehicles) {
            if (def.powered() != locos || std::abs(def.gauge - g) > 0.01) continue;
            ImGui::PushID(id.c_str());
            if (ImGui::SmallButton("+")) {
                m_draft.push_back(id);
                m_draftSkins.resize(m_draft.size());
                m_draftEngines.resize(m_draft.size());
                m_draftGenerators.resize(m_draft.size());
                m_draftGearboxes.resize(m_draft.size());
                m_draftTractionMotors.resize(m_draft.size());
            }
            ImGui::SameLine();
            ImGui::Text("%s  (%.1f m, %.0f t)", def.name.empty() ? id.c_str() : def.name.c_str(), def.length, def.mass / 1000.0);
            ImGui::PopID();
        }
        ImGui::PopID();
    }
}

void Launcher::drawConsistBuilder() {
    ImGui::SeparatorText("Sklad do postawienia");
    if (m_draft.empty()) {
        ImGui::TextDisabled("Dodaj pojazdy przyciskiem +.");
    }
    double length = 0.0, mass = 0.0;
    int remove = -1, up = -1;
    for (std::size_t i = 0; i < m_draft.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto it = m_vehicles ? m_vehicles->find(m_draft[i]) : decltype(m_vehicles->end()){};
        if (m_vehicles && it != m_vehicles->end()) {
            length += it->second.length;
            mass += it->second.mass;
        }
        if (ImGui::SmallButton("x")) remove = static_cast<int>(i);
        ImGui::SameLine();
        ImGui::BeginDisabled(i == 0);
        if (ImGui::SmallButton("^")) up = static_cast<int>(i);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == m_draft.size());
        if (ImGui::SmallButton("v")) up = static_cast<int>(i + 1);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Text("%zu. %s", i + 1, m_draft[i].c_str());
        m_draftSkins.resize(m_draft.size());
        m_draftEngines.resize(m_draft.size());
        m_draftGenerators.resize(m_draft.size());
        m_draftGearboxes.resize(m_draft.size());
        m_draftTractionMotors.resize(m_draft.size());
        if (const auto veh = m_vehicles->find(m_draft[i]); veh != m_vehicles->end() && veh->second.diesel.present && m_engines && !m_engines->empty()) {
            ImGui::SameLine();
            std::string& chosenEngine = m_draftEngines[i];
            ImGui::SetNextItemWidth(150.f);
            if (ImGui::BeginCombo("##engine", chosenEngine.empty() ? "silnik: oryg." : chosenEngine.c_str())) {
                if (ImGui::Selectable("oryginalny", chosenEngine.empty())) chosenEngine.clear();
                for (const auto& [name, e] : *m_engines) {
                    if (ImGui::Selectable(name.c_str(), name == chosenEngine)) chosenEngine = name;
                }
                ImGui::EndCombo();
            }
        }
        if (const auto veh = m_vehicles->find(m_draft[i]); veh != m_vehicles->end() && veh->second.diesel.present) {
            auto pickComponent = [&](const char* id, const char* none, std::string& chosen, const std::map<std::string, te::dyn::EngineDef>* list) {
                if (!list || list->empty()) return;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(150.f);
                if (ImGui::BeginCombo(id, chosen.empty() ? none : chosen.c_str())) {
                    if (ImGui::Selectable("oryginalna", chosen.empty())) chosen.clear();
                    for (const auto& [name, e] : *list) {
                        if (ImGui::Selectable(name.c_str(), name == chosen)) chosen = name;
                    }
                    ImGui::EndCombo();
                }
            };
            pickComponent("##gen", "pradnica: oryg.", m_draftGenerators[i], m_generators);
            pickComponent("##gbx", "skrzynia: oryg.", m_draftGearboxes[i], m_gearboxes);
            pickComponent("##tm", "silniki trakc.: oryg.", m_draftTractionMotors[i], m_tractionMotors);
            if (!m_draftTractionMotors[i].empty() && m_tractionMotors) {
                if (const auto tm = m_tractionMotors->find(m_draftTractionMotors[i]); tm != m_tractionMotors->end()) {
                    const te::dyn::EngineDef* eng = nullptr;
                    const te::dyn::EngineDef* gen = nullptr;
                    if (m_engines && !m_draftEngines[i].empty()) {
                        if (const auto e = m_engines->find(m_draftEngines[i]); e != m_engines->end()) eng = &e->second;
                    }
                    if (m_generators && !m_draftGenerators[i].empty()) {
                        if (const auto g = m_generators->find(m_draftGenerators[i]); g != m_generators->end()) gen = &g->second;
                    }
                    if (const std::string w = te::dyn::tractionMotorWarning(veh->second, eng, gen, tm->second); !w.empty()) {
                        ImGui::SameLine();
                        ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "! %s", w.c_str());
                    }
                }
            }
            if (!m_draftGenerators[i].empty() && m_generators) {
                if (const auto g = m_generators->find(m_draftGenerators[i]); g != m_generators->end()) {
                    const te::dyn::EngineDef* used = nullptr;
                    if (m_engines && !m_draftEngines[i].empty()) {
                        if (const auto e = m_engines->find(m_draftEngines[i]); e != m_engines->end()) used = &e->second;
                    }
                    if (const std::string w = te::dyn::generatorWarning(veh->second, used, g->second); !w.empty()) {
                        ImGui::SameLine();
                        ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "! %s", w.c_str());
                    }
                }
            }
        }
        if (const auto sk = m_skins ? m_skins->find(m_draft[i]) : decltype(m_skins->end()){}; m_skins && sk != m_skins->end() && !sk->second.empty()) {
            ImGui::SameLine();
            std::string& chosen = m_draftSkins[i];
            const auto cur = std::find_if(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == chosen; });
            const te::assets::SkinEntry& shown = cur == sk->second.end() ? sk->second.front() : *cur;
            ImGui::SetNextItemWidth(110.f);
            if (ImGui::BeginCombo("##skin", shown.number.empty() ? shown.stem.c_str() : shown.number.c_str())) {
                for (const te::assets::SkinEntry& e : sk->second) {
                    if (ImGui::Selectable((e.number.empty() ? e.stem : e.number + "  " + e.stem).c_str(), &e == &shown)) chosen = e.stem;
                }
                ImGui::EndCombo();
            }
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        m_draft.erase(m_draft.begin() + remove);
        m_draftSkins.erase(m_draftSkins.begin() + remove);
        m_draftEngines.erase(m_draftEngines.begin() + remove);
        m_draftGenerators.erase(m_draftGenerators.begin() + remove);
        m_draftGearboxes.erase(m_draftGearboxes.begin() + remove);
        m_draftTractionMotors.erase(m_draftTractionMotors.begin() + remove);
    }
    if (up > 0) {
        std::swap(m_draft[static_cast<std::size_t>(up)], m_draft[static_cast<std::size_t>(up - 1)]);
        std::swap(m_draftSkins[static_cast<std::size_t>(up)], m_draftSkins[static_cast<std::size_t>(up - 1)]);
        std::swap(m_draftEngines[static_cast<std::size_t>(up)], m_draftEngines[static_cast<std::size_t>(up - 1)]);
        std::swap(m_draftGenerators[static_cast<std::size_t>(up)], m_draftGenerators[static_cast<std::size_t>(up - 1)]);
        std::swap(m_draftGearboxes[static_cast<std::size_t>(up)], m_draftGearboxes[static_cast<std::size_t>(up - 1)]);
        std::swap(m_draftTractionMotors[static_cast<std::size_t>(up)], m_draftTractionMotors[static_cast<std::size_t>(up - 1)]);
    }
    if (!m_draft.empty()) {
        ImGui::Text("%zu poj., %.1f m, %.0f t", m_draft.size(), length, mass / 1000.0);
        if (ImGui::Button(m_draftDirection > 0 ? "Kierunek: +" : "Kierunek: -")) m_draftDirection = static_cast<te::i8>(-m_draftDirection);
        ImGui::SameLine();
        ImGui::Checkbox("hamulec reczny", &m_draftHandbrake);
        ImGui::SameLine();
        if (ImGui::Button("Wyczysc")) {
            m_draft.clear();
            m_draftSkins.clear();
            m_draftEngines.clear();
            m_draftGenerators.clear();
            m_draftGearboxes.clear();
            m_draftTractionMotors.clear();
        }
        ImGui::TextDisabled("Kliknij tor na mapie, zeby postawic (czolo w punkcie).");
    }
}

void Launcher::drawPlacedList() {
    ImGui::SeparatorText("Postawione sklady");
    if (m_scenario.consists.empty()) ImGui::TextDisabled("Brak.");
    int erase = -1;
    ImGui::PushID("placed");
    for (std::size_t i = 0; i < m_scenario.consists.size(); ++i) {
        te::world::ScenarioConsist& c = m_scenario.consists[i];
        ImGui::PushID(static_cast<int>(i));
        const te::u16 number = c.front.segment < m_track.segments().size() ? m_track.segment(c.front.segment).number : 0;
        std::string label = std::format("{}. {} poj., tor {}", i + 1, c.vehicles.size(),
                                        number ? std::to_string(number) : std::format("s{}", c.front.segment));
        if (ImGui::Selectable(label.c_str(), m_selected == static_cast<int>(i), 0, {180.f, 0.f})) m_selected = static_cast<int>(i);
        ImGui::SameLine();
        if (ImGui::RadioButton("gracz", c.player)) {
            for (auto& o : m_scenario.consists) o.player = false;
            c.player = true;
        }
        ImGui::SameLine();
        ImGui::Checkbox("hr", &c.handbrake);
        ImGui::SameLine();
        if (ImGui::SmallButton("<>")) {
            te::world::ScenarioConsist flipped = c;
            flipped.front.direction = static_cast<te::i8>(-c.front.direction);
            const std::string err = validate(flipped, i);
            if (err.empty()) {
                c = flipped;
                m_placed[i] = layout(c);
            } else {
                m_message = "Obrot: " + err;
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) erase = static_cast<int>(i);
        if (!m_placed[i].error.empty()) ImGui::TextColored({1.f, 0.4f, 0.3f, 1.f}, "  %s", m_placed[i].error.c_str());
        ImGui::PopID();
    }
    ImGui::PopID();
    if (erase >= 0) {
        m_scenario.consists.erase(m_scenario.consists.begin() + erase);
        m_placed.erase(m_placed.begin() + erase);
        m_selected = -1;
    }
}

glm::vec2 Launcher::toScreen(const glm::dvec2& p) const {
    const glm::dvec2 d = (p - m_center) * m_scale;
    return m_mapOrigin + m_mapSize * 0.5f + glm::vec2(d);
}

glm::dvec2 Launcher::toWorld(const glm::vec2& p) const {
    return m_center + glm::dvec2(p - m_mapOrigin - m_mapSize * 0.5f) / m_scale;
}

void Launcher::drawMap() {
    ImGui::BeginChild("map", {0.f, 0.f}, ImGuiChildFlags_Borders);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const bool firstSize = m_mapSize == glm::vec2(1.f);
    m_mapOrigin = {origin.x, origin.y};
    m_mapSize = {std::max(avail.x, 50.f), std::max(avail.y, 50.f)};
    if (firstSize && m_trackLoaded) {
        const std::string stem = m_scenario.station;
        auto consists = m_scenario.consists;
        selectStation(stem);
        m_scenario.consists = std::move(consists);
        rebuildPlaced();
    }
    ImGui::InvisibleButton("canvas", {m_mapSize.x, m_mapSize.y}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(origin, {origin.x + m_mapSize.x, origin.y + m_mapSize.y}, true);
    dl->AddRectFilled(origin, {origin.x + m_mapSize.x, origin.y + m_mapSize.y}, IM_COL32(25, 30, 28, 255));

    if (hovered && io.MouseWheel != 0.f) {
        const glm::vec2 mouse{io.MousePos.x, io.MousePos.y};
        const glm::dvec2 before = toWorld(mouse);
        m_scale = std::clamp(m_scale * std::pow(1.2, io.MouseWheel), 0.02, 40.0);
        m_center += before - toWorld(mouse);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        m_center -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) / m_scale;
    }

    for (const auto& line : m_lines) {
        for (std::size_t i = 1; i < line.size(); ++i) {
            const glm::vec2 a = toScreen(line[i - 1]), b = toScreen(line[i]);
            dl->AddLine({a.x, a.y}, {b.x, b.y}, kTrackColor, 1.5f);
        }
    }
    if (m_scale > 0.6) {
        for (const te::rail::TrackSegment& seg : m_track.segments()) {
            if (seg.number == 0) continue;
            const glm::vec2 p = toScreen(xz(seg.curve.position(seg.curve.length() * 0.5)));
            const std::string text = std::to_string(seg.number);
            dl->AddText({p.x + 3.f, p.y - 14.f}, IM_COL32(200, 200, 160, 255), text.c_str());
        }
    }

    for (std::size_t k = 0; k < m_placed.size(); ++k) {
        const bool selected = m_selected == static_cast<int>(k);
        for (const VehicleSpan& v : m_placed[k].vehicles) {
            const glm::vec2 a = toScreen(v.a), b = toScreen(v.b);
            if (selected) dl->AddLine({a.x, a.y}, {b.x, b.y}, kSelectedColor, 9.f);
            dl->AddLine({a.x, a.y}, {b.x, b.y}, v.powered ? kLocoColor : kWagonColor, 6.f);
        }
        if (!m_placed[k].vehicles.empty()) {
            const glm::vec2 f = toScreen(m_placed[k].vehicles.front().a);
            drawFrontArrow(dl, f, toScreen(m_placed[k].vehicles.front().b), kSelectedColor);
            const std::string tag = std::format("{}{}", k + 1, m_scenario.consists[k].player ? " (gracz)" : "");
            dl->AddCircleFilled({f.x, f.y}, 4.f, kSelectedColor);
            dl->AddText({f.x + 6.f, f.y + 2.f}, kSelectedColor, tag.c_str());
        }
    }

    m_hoverValid = false;
    if (hovered && m_trackLoaded) {
        const glm::dvec2 w = toWorld({io.MousePos.x, io.MousePos.y});
        if (const auto near = m_track.nearest({w.x, 0.0, w.y}, 12.0 / m_scale)) {
            m_hover = {near->segment, near->s, m_draftDirection};
            m_hoverValid = true;
            const glm::vec2 p = toScreen(xz(m_track.worldPosition(m_hover)));
            dl->AddCircle({p.x, p.y}, 6.f, kHoverColor, 0, 2.f);
            if (!m_draft.empty()) {
                te::world::ScenarioConsist preview{m_hover, m_draft, m_draftSkins, false, m_draftHandbrake, m_draftEngines, m_draftGenerators, m_draftGearboxes, {}, m_draftTractionMotors};
                const PlacedView view = layout(preview);
                for (const VehicleSpan& v : view.vehicles) {
                    const glm::vec2 a = toScreen(v.a), b = toScreen(v.b);
                    dl->AddLine({a.x, a.y}, {b.x, b.y}, IM_COL32(255, 220, 60, 140), 6.f);
                }
                if (!view.vehicles.empty()) {
                    drawFrontArrow(dl, toScreen(view.vehicles.front().a), toScreen(view.vehicles.front().b), IM_COL32(255, 220, 60, 230));
                }
            }
            const te::u16 number = m_track.segment(m_hover.segment).number;
            ImGui::SetTooltip("tor %s, s = %.1f m", number ? std::to_string(number).c_str() : "-", m_hover.s);
        }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (m_hoverValid && !m_draft.empty()) {
            te::world::ScenarioConsist c{m_hover, m_draft, m_draftSkins, false, m_draftHandbrake, m_draftEngines, m_draftGenerators, m_draftGearboxes, {}, m_draftTractionMotors};
            const std::string err = validate(c, m_placed.size());
            if (err.empty()) {
                const bool powered = std::any_of(m_draft.begin(), m_draft.end(), [&](const std::string& id) {
                    const auto it = m_vehicles->find(id);
                    return it != m_vehicles->end() && it->second.powered();
                });
                c.player = powered && std::none_of(m_scenario.consists.begin(), m_scenario.consists.end(),
                                                   [](const te::world::ScenarioConsist& o) { return o.player; });
                m_scenario.consists.push_back(c);
                m_placed.push_back(layout(c));
                m_selected = static_cast<int>(m_placed.size()) - 1;
                m_message = std::format("Postawiono sklad {}.", m_placed.size());
            } else {
                m_message = "Nie mozna postawic: " + err;
            }
        } else if (m_hoverValid) {
            m_message = "Najpierw zbuduj sklad (przyciski +).";
        }
    }
    dl->AddText({origin.x + 8.f, origin.y + 6.f}, IM_COL32(200, 200, 200, 255),
                "LPM: postaw sklad   PPM: przesun   kolko: zoom");
    dl->PopClipRect();
    ImGui::EndChild();
}

} // namespace game
