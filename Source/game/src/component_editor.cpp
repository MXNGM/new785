#include "component_editor.hpp"

#include "ui_theme.hpp"

#include "te/dyn/vehicle_def.hpp"

#include <imgui.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <sstream>

namespace game {

namespace fs = std::filesystem;
using te::dyn::ComponentKind;

namespace {

using Field = ComponentEditor::Field;

const std::vector<Field>& engineFields() {
    static const std::vector<Field> f{
        {"info.power_kw", "Ogólne", "Moc znamionowa", "kW", 100, 4000, 588, "Moc silnika na wale (dane opisowe i wykres)."},
        {"info.mass_kg", "Ogólne", "Masa", "kg", 500, 30000, 7400, "Masa silnika (dane opisowe)."},
        {"info.layout", "Ogólne", "Układ", "", 0, 0, 0, "Np. V, rzędowy.", true},
        {"info.cylinders", "Ogólne", "Cylindry", "", 0, 0, 0, "Liczba cylindrów.", true},
        {"info.stroke_mm", "Ogólne", "Skok", "mm", 0, 0, 0, "Skok tłoka (dane opisowe).", true},
        {"diesel.idle_rpm", "Obroty", "Obroty jałowe", "obr/min", 100, 1200, 496, "Obroty na biegu jałowym."},
        {"diesel.max_rpm", "Obroty", "Obroty znamionowe", "obr/min", 300, 2200, 1000, "Obroty maksymalne = znamionowe; wchodzą do ostrzeżeń o niezgodności."},
        {"diesel.rpm_up_per_s", "Obroty", "Narastanie obrotów", "obr/min/s", 20, 600, 180, "Jak szybko rosną obroty."},
        {"diesel.rpm_down_per_s", "Obroty", "Opadanie obrotów", "obr/min/s", 20, 900, 300, "Jak szybko spadają obroty."},
        {"diesel.idle_notch_share", "Regulator", "Część nastawnika na jałowym", "", 0, 0.9, 0.36, "Odcinek drogi nastawnika, na którym silnik pracuje na obrotach jałowych."},
        {"diesel.power_exponent", "Moment i moc", "Wykładnik mocy", "", 0, 4, 2, "Moc ~ (obroty/max)^n wzdłuż linii regulatora."},
        {"diesel.crank_rpm", "Rozruch", "Obroty rozruchu", "obr/min", 30, 400, 127, "Obroty kręcone rozrusznikiem."},
        {"diesel.crank_s", "Rozruch", "Czas rozruchu", "s", 0.5, 10, 2.5, "Kręcenie, zanim silnik odpali."},
        {"diesel.min_oil_start_bar", "Rozruch", "Ciśnienie oleju do rozruchu", "bar", 0, 3, 0.7, ""},
        {"diesel.min_fuel_start_bar", "Rozruch", "Ciśnienie paliwa do rozruchu", "bar", 0, 4, 1, ""},
        {"diesel.min_start_charge", "Rozruch", "Naładowanie baterii do rozruchu", "", 0, 1, 0.15, ""},
        {"diesel.min_oil_run_bar", "Rozruch", "Minimalne ciśnienie oleju w pracy", "bar", 0, 5, 2, "Poniżej silnik gaśnie."},
        {"diesel.oil_idle_bar", "Rozruch", "Ciśnienie oleju na jałowym", "bar", 0, 8, 3, ""},
        {"diesel.oil_rated_bar", "Rozruch", "Ciśnienie oleju znamionowe", "bar", 0, 10, 5, ""},
        {"diesel.idle_fuel_l_per_h", "Paliwo", "Zużycie na jałowym", "l/h", 1, 120, 25, ""},
        {"diesel.full_fuel_l_per_h", "Paliwo", "Zużycie przy pełnej mocy", "l/h", 10, 600, 155, ""},
        {"diesel.idle_heat_kw", "Temperatury", "Ciepło na jałowym", "kW", 1, 400, 45, "Ciepło oddawane do wody."},
        {"diesel.rpm_heat_kw", "Temperatury", "Ciepło od obrotów", "kW", 1, 600, 100, ""},
        {"diesel.load_heat_kw", "Temperatury", "Ciepło od obciążenia", "kW", 1, 1500, 340, ""},
        {"diesel.coolant_mj_per_k", "Temperatury", "Pojemność cieplna wody", "MJ/K", 0.5, 30, 5.5, ""},
        {"diesel.radiator_w_per_k", "Temperatury", "Chłodnica", "W/K", 500, 30000, 4660, ""},
        {"diesel.fan_gain", "Temperatury", "Wzmocnienie wentylatora", "", 0, 2, 0.6, ""},
        {"diesel.shutters_open_c", "Temperatury", "Żaluzje otwierają się", "°C", 40, 100, 75, ""},
        {"diesel.shutters_close_c", "Temperatury", "Żaluzje zamykają się", "°C", 40, 100, 70, ""},
        {"diesel.fan_on_c", "Temperatury", "Wentylator włącza się", "°C", 40, 110, 82, ""},
        {"diesel.fan_off_c", "Temperatury", "Wentylator wyłącza się", "°C", 40, 110, 78, ""},
        {"diesel.coolant_warn_c", "Temperatury", "Ostrzeżenie temperatury", "°C", 60, 120, 92, ""},
        {"diesel.coolant_trip_c", "Temperatury", "Wyłączenie temperatury", "°C", 60, 130, 98, "Silnik gaśnie."},
    };
    return f;
}

const std::vector<Field>& generatorFields() {
    static const std::vector<Field> f{
        {"info.power_kw", "Ogólne", "Moc ciągła", "kW", 100, 3000, 1000, "Dane opisowe, wchodzą do ostrzeżeń.", false},
        {"info.rated_rpm", "Ogólne", "Obroty znamionowe", "obr/min", 300, 2200, 1000, "Dane opisowe, porównywane z obrotami silnika.", false},
        {"info.voltage_v", "Ogólne", "Napięcie", "V", 0, 0, 0, "Np. 725 albo 356/570.", true},
        {"info.current_a", "Ogólne", "Prąd ciągły", "A", 0, 0, 0, "Np. 1600 albo 3570/2230.", true},
        {"info.exciter", "Ogólne", "Wzbudnica", "", 0, 0, 0, "Opis wzbudnicy.", true},
        {"info.mass_kg", "Ogólne", "Masa", "kg", 500, 15000, 7000, "Dane opisowe.", false},
        {"diesel.excitation_up_s", "Wzbudzenie", "Narastanie wzbudzenia", "s", 0, 20, 5, "Stała czasu narastania; 0 = natychmiast."},
        {"diesel.excitation_down_s", "Wzbudzenie", "Opadanie wzbudzenia", "s", 0, 20, 1, ""},
        {"diesel.hyperbola_speed_ms", "Charakterystyka", "Prędkość hiperboli", "m/s", 0, 10, 1.944, "Poniżej siła ograniczona prądem, powyżej mocą."},
    };
    return f;
}

const std::vector<Field>& gearboxFields() {
    static const std::vector<Field> f{};
    return f;
}

double parseNumber(const std::string& text, bool& ok) {
    double x = 0.0;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), x);
    ok = r.ec == std::errc{} && r.ptr == text.data() + text.size() && std::isfinite(x);
    return x;
}

std::string trim(std::string s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    return s;
}

std::string lowered(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

const std::vector<ComponentEditor::Field>& ComponentEditor::fields() const {
    return m_kind == ComponentKind::Engine ? engineFields() : m_kind == ComponentKind::Generator ? generatorFields() : gearboxFields();
}

void ComponentEditor::scan() {
    m_entries.clear();
    std::error_code ec;
    const std::string ext = te::dyn::componentExtension(m_kind);
    for (const auto& e : fs::directory_iterator(m_dir, ec)) {
        const std::string file = e.path().filename().string();
        if (!file.ends_with(ext)) continue;
        m_entries.push_back({e.path(), file.substr(0, file.size() - ext.size())});
    }
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    m_scanned = true;
}

void ComponentEditor::load(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    m_lines.clear();
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        m_lines.push_back(line);
    }
    m_path = path;
    m_dirty = false;
    m_error.clear();
    m_message.clear();
    m_confirmDelete = false;
    std::strncpy(m_saveAs, get("name").c_str(), sizeof(m_saveAs) - 1);
    m_saveAs[sizeof(m_saveAs) - 1] = 0;
}

std::string ComponentEditor::get(const std::string& key, std::string* comment) const {
    for (const std::string& raw : m_lines) {
        const std::size_t hash = raw.find('#');
        const std::string body = trim(raw.substr(0, hash));
        const std::size_t eq = body.find('=');
        if (eq == std::string::npos || trim(body.substr(0, eq)) != key) continue;
        if (comment) *comment = hash == std::string::npos ? std::string{} : trim(raw.substr(hash + 1));
        return trim(body.substr(eq + 1));
    }
    if (comment) comment->clear();
    return {};
}

void ComponentEditor::set(const std::string& key, const std::string& value) {
    for (std::string& raw : m_lines) {
        const std::size_t hash = raw.find('#');
        const std::string body = trim(raw.substr(0, hash));
        const std::size_t eq = body.find('=');
        if (eq == std::string::npos || trim(body.substr(0, eq)) != key) continue;
        raw = key + " = " + value + (hash == std::string::npos ? std::string{} : "  " + raw.substr(hash));
        m_dirty = true;
        return;
    }
    m_lines.push_back(key + " = " + value + "  # ASSUMPTION szacunek (edytor)");
    m_dirty = true;
}

void ComponentEditor::clearComment(const std::string& key) {
    for (std::string& raw : m_lines) {
        const std::size_t hash = raw.find('#');
        const std::string body = trim(raw.substr(0, hash));
        const std::size_t eq = body.find('=');
        if (eq == std::string::npos || trim(body.substr(0, eq)) != key) continue;
        raw = body;
        m_dirty = true;
        return;
    }
}

double ComponentEditor::number(const std::string& key, double fallback) const {
    const std::string v = get(key);
    if (v.empty()) return fallback;
    std::istringstream ss(v);
    double lead = 0.0;
    return ss >> lead ? lead : fallback;
}

void ComponentEditor::save(const fs::path& path) {
    std::string text;
    for (const std::string& l : m_lines) text += l + '\n';
    auto check = te::dyn::parseEngineDef(text, m_kind);
    if (!check) {
        m_error = check.error().message;
        return;
    }
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out) {
        m_error = "Nie da się zapisać " + path.string();
        return;
    }
    m_path = path;
    m_dirty = false;
    m_error.clear();
    m_changed = true;
    m_message = "Zapisano " + path.filename().string();
    scan();
}

void ComponentEditor::create(const std::string& name) {
    m_lines = {"# Nowy komponent (edytor komponentow). Brakujace wartosci to ASSUMPTION do uzupelnienia.", "name = " + name, "maker = "};
    m_path = m_dir / (name + te::dyn::componentExtension(m_kind));
    m_dirty = true;
    m_selected = -1;
    m_error.clear();
    std::strncpy(m_saveAs, name.c_str(), sizeof(m_saveAs) - 1);
    m_saveAs[sizeof(m_saveAs) - 1] = 0;
}

std::vector<std::string> ComponentEditor::soundPacks() const {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(m_dir, ec)) {
        if (e.is_directory() && fs::exists(e.path() / "sounds.txt")) out.push_back(e.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

void ComponentEditor::drawLibrary(float width, float height) {
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20.f, 22.f});
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##comp_library", nullptr, kFlags)) {
        ui::display("Komponenty", 36.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 6.f});
        const char* tabs[] = {"Silniki", "Prądnice", "Skrzynie"};
        const ComponentKind kinds[] = {ComponentKind::Engine, ComponentKind::Generator, ComponentKind::Gearbox};
        const float tw = (width - 40.f - 12.f) / 3.f;
        for (int i = 0; i < 3; ++i) {
            if (i) ImGui::SameLine(0.f, 6.f);
            if (ui::tile(tabs[i], tw, 34.f, m_kind == kinds[i]) && m_kind != kinds[i]) {
                m_kind = kinds[i];
                m_selected = -1;
                m_lines.clear();
                m_path.clear();
                m_scanned = false;
            }
        }
        ImGui::Dummy({0.f, 6.f});
        ImGui::SetNextItemWidth(width - 40.f);
        ImGui::InputTextWithHint("##search", "Szukaj…", m_search, sizeof(m_search));
        ImGui::BeginChild("##comp_list", {0.f, -150.f}, ImGuiChildFlags_None);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
        const std::string needle = lowered(m_search);
        for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
            const Entry& e = m_entries[static_cast<std::size_t>(i)];
            if (!needle.empty() && lowered(e.name).find(needle) == std::string::npos) continue;
            ImGui::PushID(i);
            if (ui::menuRow(e.name.c_str(), nullptr, width - 44.f, ui::RowStyle::Panel, true, i == m_selected)) {
                m_selected = i;
                load(e.path);
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::EndChild();
        const float bw = (width - 40.f - 8.f) * 0.5f;
        if (ui::tile("Nowy", bw, 34.f)) create("Nowy - lokomotywa");
        ImGui::SameLine(0.f, 8.f);
        if (ui::tile("Duplikuj", bw, 34.f) && !m_lines.empty()) {
            const std::string base = get("name") + " kopia";
            set("name", base);
            m_path = m_dir / (base + te::dyn::componentExtension(m_kind));
            std::strncpy(m_saveAs, base.c_str(), sizeof(m_saveAs) - 1);
            m_saveAs[sizeof(m_saveAs) - 1] = 0;
            m_selected = -1;
        }
        ImGui::Dummy({0.f, 4.f});
        if (!m_confirmDelete) {
            if (ui::tile("Usuń", width - 40.f, 34.f) && m_selected >= 0) m_confirmDelete = true;
        } else {
            ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "Usunąć %s?", get("name").c_str());
            if (ui::tile("Tak, usuń", bw, 34.f)) {
                std::error_code ec;
                fs::remove(m_path, ec);
                m_lines.clear();
                m_path.clear();
                m_selected = -1;
                m_confirmDelete = false;
                m_changed = true;
                scan();
            }
            ImGui::SameLine(0.f, 8.f);
            if (ui::tile("Nie", bw, 34.f)) m_confirmDelete = false;
        }
        ImGui::Dummy({0.f, 8.f});
        if (ui::textLink("Zamknij (Esc)")) m_open = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void ComponentEditor::drawForm(float x, float width, float height) {
    ImGui::SetNextWindowPos({x, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24.f, 22.f});
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##comp_form", nullptr, kFlags)) {
        if (m_lines.empty()) {
            ui::display("Wybierz komponent z listy albo utwórz Nowy.", 26.f, ui::kConcrete);
        } else {
            const float inner = width - 48.f;
            ui::display(get("name").c_str(), 34.f, ui::kSignWhite);
            if (m_dirty) {
                ImGui::SameLine();
                ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, " (niezapisane)");
            }
            ImGui::BeginChild("##comp_fields", {0.f, -190.f}, ImGuiChildFlags_None);
            char buf[128];
            std::strncpy(buf, get("name").c_str(), sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = 0;
            ImGui::TextUnformatted("Nazwa ({element} - {lokomotywa})");
            ImGui::SetNextItemWidth(inner);
            if (ImGui::InputText("##name", buf, sizeof(buf)) && buf[0]) set("name", buf);
            std::strncpy(buf, get("maker").c_str(), sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = 0;
            ImGui::TextUnformatted("Producent");
            ImGui::SetNextItemWidth(inner);
            if (ImGui::InputText("##maker", buf, sizeof(buf)) && buf[0]) set("maker", buf);
            if (m_kind == ComponentKind::Engine) {
                ImGui::TextUnformatted("Paczka dźwięków");
                const std::string cur = get("sounds");
                ImGui::SetNextItemWidth(inner);
                if (ImGui::BeginCombo("##sounds", cur.empty() ? "(brak)" : cur.c_str())) {
                    for (const std::string& p : soundPacks()) {
                        if (ImGui::Selectable(p.c_str(), p == cur)) set("sounds", p);
                    }
                    ImGui::EndCombo();
                }
                ImGui::TextDisabled("Dźwięk silnika: przycisk Testuj w Lokomotywowni.");
            }
            if (fields().empty()) {
                ImGui::Dummy({0.f, 8.f});
                ImGui::TextWrapped("Skrzynia biegów nie ma jeszcze parametrów symulacji: żaden pojazd w grze jej nie ma (przekładnia elektryczna). Zapisują się tylko nazwa i producent.");
            }
            std::string group;
            bool open = true;
            int id = 0;
            for (const Field& f : fields()) {
                if (group != f.group) {
                    group = f.group;
                    ImGui::Dummy({0.f, 6.f});
                    open = ImGui::CollapsingHeader(f.group, ImGuiTreeNodeFlags_DefaultOpen);
                }
                if (!open) continue;
                ImGui::PushID(id++);
                std::string comment;
                const std::string value = get(f.key, &comment);
                const bool missing = value.empty();
                const bool estimate = comment.find("ASSUMPTION") != std::string::npos;
                ImGui::TextUnformatted(f.label);
                const bool labelHovered = ImGui::IsItemHovered();
                if (missing) {
                    ImGui::SameLine();
                    ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "[brak danych]");
                } else if (estimate) {
                    ImGui::SameLine();
                    ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "[szacunek]");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", comment.c_str());
                }
                if (labelHovered && f.tip && f.tip[0]) ImGui::SetTooltip("%s", f.tip);
                if (f.text) {
                    char text[96];
                    std::strncpy(text, value.c_str(), sizeof(text) - 1);
                    text[sizeof(text) - 1] = 0;
                    ImGui::SetNextItemWidth(inner - 60.f);
                    if (ImGui::InputText("##t", text, sizeof(text)) && text[0]) set(f.key, text);
                } else {
                    double v = f.def;
                    if (!missing) {
                        std::istringstream ss(value);
                        ss >> v;
                    }
                    float shown = static_cast<float>(v);
                    ImGui::SetNextItemWidth(inner - 190.f);
                    if (ImGui::SliderFloat("##s", &shown, static_cast<float>(f.min), static_cast<float>(f.max), "%.6g")) {
                        set(f.key, std::format("{:.6g}", static_cast<double>(shown)));
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(90.f);
                    double typed = v;
                    if (ImGui::InputDouble("##n", &typed, 0.0, 0.0, "%.6g") && std::isfinite(typed)) set(f.key, std::format("{:.6g}", typed));
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", f.unit);
                    if (!missing && (v < f.min || v > f.max)) {
                        ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "poza zakresem %.4g .. %.4g", f.min, f.max);
                    }
                }
                if ((estimate || missing) && ImGui::SmallButton(missing ? "Wpisz domyślną" : "Potwierdź")) {
                    if (missing) set(f.key, f.text ? std::string("?") : std::format("{:.4g}", f.def));
                    else clearComment(f.key);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (!m_error.empty()) ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "%s", m_error.c_str());
            else if (!m_message.empty()) ImGui::TextColored({0.6f, 0.9f, 0.6f, 1.f}, "%s", m_message.c_str());
            const float bw = (inner - 16.f) / 3.f;
            if (ui::bigButton("Zapisz", {bw, 48.f}, m_dirty || !fs::exists(m_path))) save(m_path);
            ImGui::SameLine(0.f, 8.f);
            ImGui::SetNextItemWidth(bw);
            ImGui::InputText("##saveas", m_saveAs, sizeof(m_saveAs));
            ImGui::SameLine(0.f, 8.f);
            if (ui::tile("Zapisz jako", bw, 40.f) && m_saveAs[0]) {
                set("name", m_saveAs);
                save(m_dir / (std::string(m_saveAs) + te::dyn::componentExtension(m_kind)));
            }
            if (m_kind == ComponentKind::Engine) {
                const bool ready = !m_dirty && fs::exists(m_path);
                if (ui::bigButton(ready ? "Testuj w Lokomotywowni (3D, dźwięk)" : "Zapisz, żeby testować w Lokomotywowni", {inner, 44.f}, ready)) m_test = get("name");
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void ComponentEditor::rebuildBench() {
    std::string text;
    for (const std::string& l : m_lines) text += l + '\n';
    if (text == m_benchText) return;
    m_benchText = text;
    m_benchOk = false;
    if (m_kind != ComponentKind::Engine) return;
    auto engine = te::dyn::parseEngineDef(text, ComponentKind::Engine);
    if (!engine) return;
    te::dyn::VehicleDef def = te::dyn::sm42();
    def.diesel.engineless = false;
    if (!te::dyn::applyEngine(def, engine.value())) return;
    m_benchDef = def.diesel;
    m_bench = te::dyn::initialDieselState(m_benchDef);
    m_traceRpm.clear();
    m_traceTemp.clear();
    m_benchTime = 0.0;
    m_benchOk = true;
}

void ComponentEditor::drawDial(float cx, float cy, float radius, float fraction, float warnFrom, const char* label, const char* text) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    constexpr float kStart = 2.35619f; // 135 deg
    constexpr float kSweep = 4.71239f; // 270 deg
    dl->PathArcTo({cx, cy}, radius, kStart, kStart + kSweep, 40);
    dl->PathStroke(IM_COL32(70, 100, 150, 255), 9.f, ImDrawFlags_None);
    const float f = std::clamp(fraction, 0.f, 1.f);
    if (f > 0.f) {
        dl->PathArcTo({cx, cy}, radius, kStart, kStart + kSweep * f, 40);
        dl->PathStroke(f >= warnFrom ? IM_COL32(200, 16, 46, 255) : IM_COL32(242, 194, 0, 255), 9.f, ImDrawFlags_None);
    }
    const float a = kStart + kSweep * f;
    dl->AddLine({cx, cy}, {cx + std::cos(a) * (radius - 6.f), cy + std::sin(a) * (radius - 6.f)}, IM_COL32(244, 244, 239, 255), 2.f);
    dl->AddCircleFilled({cx, cy}, 4.f, IM_COL32(244, 244, 239, 255));
    const ImVec2 t = ImGui::CalcTextSize(text);
    dl->AddText({cx - t.x * 0.5f, cy + radius * 0.35f}, IM_COL32(244, 244, 239, 255), text);
    const ImVec2 l = ImGui::CalcTextSize(label);
    dl->AddText({cx - l.x * 0.5f, cy + radius * 0.35f + 18.f}, IM_COL32(154, 160, 166, 255), label);
}

void ComponentEditor::drawBench(float width) {
    rebuildBench();
    ui::heading("Stanowisko prób");
    if (!m_benchOk) {
        ImGui::TextWrapped("Napraw błędy w pliku, żeby uruchomić silnik na stanowisku.");
        return;
    }
    const float half = (width - 6.f) / 2.f;
    if (ui::tile("Bateria", half, 30.f, m_benchBattery)) m_benchBattery = !m_benchBattery;
    ImGui::SameLine(0.f, 6.f);
    if (ui::tile("Pompa paliwa", half, 30.f, m_benchFuel)) m_benchFuel = !m_benchFuel;
    if (ui::tile("Pompa oleju", half, 30.f, m_benchOil)) m_benchOil = !m_benchOil;
    ImGui::SameLine(0.f, 6.f);
    ui::tile("Rozruch (trzymaj)", half, 30.f, m_bench.starterHeld);
    m_bench.starterHeld = ImGui::IsItemActive();
    ui::tile("Stop (trzymaj)", width, 30.f, m_bench.stopHeld);
    m_bench.stopHeld = ImGui::IsItemActive();
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##notch", &m_benchNotch, 0.f, 1.f, "nastawnik %.2f");
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##load", &m_benchLoad, 0.f, 1.f, "obciążenie %.2f");
    m_bench.batteryOn = m_benchBattery;
    m_bench.fuelPumpOn = m_benchFuel;
    m_bench.oilPumpOn = m_benchOil;
    double dt = std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 0.1);
    while (dt > 1e-6) {
        const double h = std::min(dt, 1.0 / 60.0);
        te::dyn::stepDiesel(m_benchDef, m_bench, static_cast<double>(m_benchNotch), 0.0, static_cast<double>(m_benchLoad),
                            static_cast<double>(m_benchLoad), h);
        m_benchTime += h;
        dt -= h;
    }
    static double lastSample = 0.0;
    if (m_benchTime - lastSample > 0.25 || m_benchTime < lastSample) {
        lastSample = m_benchTime;
        m_traceRpm.push_back(static_cast<float>(m_bench.rpm));
        m_traceTemp.push_back(static_cast<float>(m_bench.coolant));
        if (m_traceRpm.size() > 240) {
            m_traceRpm.erase(m_traceRpm.begin());
            m_traceTemp.erase(m_traceTemp.begin());
        }
    }
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float radius = std::min(width / 4.f - 6.f, 52.f);
    const float cy = o.y + radius + 8.f;
    const float maxRpm = static_cast<float>(std::max(1.0, m_benchDef.maxRpm));
    drawDial(o.x + width * 0.125f, cy, radius, static_cast<float>(m_bench.rpm) / maxRpm, 1.01f, "obr/min", std::format("{:.0f}", m_bench.rpm).c_str());
    drawDial(o.x + width * 0.375f, cy, radius, static_cast<float>(m_bench.coolant) / 120.f, static_cast<float>(m_benchDef.coolantWarn) / 120.f, "woda °C", std::format("{:.0f}", m_bench.coolant).c_str());
    drawDial(o.x + width * 0.625f, cy, radius, static_cast<float>(m_bench.oilPressure) / 8.f, 1.01f, "olej bar", std::format("{:.1f}", m_bench.oilPressure).c_str());
    drawDial(o.x + width * 0.875f, cy, radius, static_cast<float>(m_bench.powerCap * m_benchLoad), 1.01f, "moc", std::format("{:.0f} %", m_bench.powerCap * m_benchLoad * 100.0).c_str());
    ImGui::Dummy({width, radius * 2.f + 40.f});
    const char* state = m_bench.running ? "pracuje" : m_bench.cranking ? "rozruch" : "stoi";
    ImGui::TextColored(m_bench.running ? ImVec4{0.6f, 0.9f, 0.6f, 1.f} : ImVec4{1.f, 0.8f, 0.2f, 1.f}, "Silnik: %s", state);
    if (m_bench.lastStop != te::dyn::DieselStop::None && !m_bench.running) {
        const char* why = m_bench.lastStop == te::dyn::DieselStop::NoFuel ? "brak paliwa" : m_bench.lastStop == te::dyn::DieselStop::LowOil ? "niskie ciśnienie oleju" : m_bench.lastStop == te::dyn::DieselStop::Overheat ? "przegrzanie" : m_bench.lastStop == te::dyn::DieselStop::Commanded ? "zatrzymany" : "zgasł";
        ImGui::SameLine();
        ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "(%s)", why);
    }
    std::vector<std::pair<float, float>> rpm, temp;
    for (std::size_t i = 0; i < m_traceRpm.size(); ++i) {
        rpm.emplace_back(static_cast<float>(i), m_traceRpm[i]);
        temp.emplace_back(static_cast<float>(i), m_traceTemp[i]);
    }
    drawPlot("Przebieg w czasie", width, 110.f, rpm, temp, "czas", "obroty", "woda");
}

void ComponentEditor::drawPlot(const char* title, float width, float height, const std::vector<std::pair<float, float>>& a,
                               const std::vector<std::pair<float, float>>& b, const char* xLabel, const char* yA, const char* yB) {
    ImGui::TextUnformatted(title);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy({width, height});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(o, {o.x + width, o.y + height}, IM_COL32(11, 30, 58, 255));
    dl->AddRect(o, {o.x + width, o.y + height}, IM_COL32(154, 160, 166, 255));
    float xMax = 0.f, yMax = 0.f;
    for (const auto& p : a) {
        xMax = std::max(xMax, p.first);
        yMax = std::max(yMax, p.second);
    }
    for (const auto& p : b) {
        xMax = std::max(xMax, p.first);
        yMax = std::max(yMax, p.second);
    }
    auto plot = [&](const std::vector<std::pair<float, float>>& pts, ImU32 color) {
        if (pts.size() < 2 || xMax <= 0.f || yMax <= 0.f) return;
        std::vector<ImVec2> screen;
        for (const auto& p : pts) screen.push_back({o.x + 8.f + p.first / xMax * (width - 16.f), o.y + height - 8.f - p.second / yMax * (height - 16.f)});
        dl->AddPolyline(screen.data(), static_cast<int>(screen.size()), color, 2.f, ImDrawFlags_None);
    };
    plot(a, IM_COL32(242, 194, 0, 255));
    plot(b, IM_COL32(120, 200, 255, 255));
    dl->AddText({o.x + 8.f, o.y + 4.f}, IM_COL32(242, 194, 0, 255), yA);
    if (yB && yB[0]) dl->AddText({o.x + 8.f, o.y + 22.f}, IM_COL32(120, 200, 255, 255), yB);
    dl->AddText({o.x + width - 8.f - ImGui::CalcTextSize(xLabel).x, o.y + height - 22.f}, IM_COL32(154, 160, 166, 255), xLabel);
}

void ComponentEditor::drawCharts(float x, float width, float height) {
    ImGui::SetNextWindowPos({x, 0.f});
    ImGui::SetNextWindowSize({width, height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavy);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20.f, 22.f});
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##comp_charts", nullptr, kFlags)) {
        ui::display("Podgląd", 30.f, ui::kSignWhite);
        const float w = width - 40.f;
        if (m_lines.empty()) {
            ImGui::TextDisabled("Wybierz komponent.");
        } else if (m_kind == ComponentKind::Engine) {
            const double power = number("info.power_kw", 588.0);
            const double maxRpm = std::max(100.0, number("diesel.max_rpm", 1000.0));
            const double idle = number("diesel.idle_rpm", 496.0);
            const double expo = number("diesel.power_exponent", 2.0);
            std::vector<std::pair<float, float>> p, t;
            for (int i = 0; i <= 40; ++i) {
                const double rpm = idle + (maxRpm - idle) * i / 40.0;
                const double kw = power * std::pow(rpm / maxRpm, expo);
                p.emplace_back(static_cast<float>(rpm), static_cast<float>(kw));
                t.emplace_back(static_cast<float>(rpm), static_cast<float>(kw * 1000.0 / (rpm * 2.0 * 3.14159265 / 60.0)));
            }
            drawPlot("Moc w funkcji obrotów", w, 110.f, p, {}, "obr/min", std::format("moc, max {:.0f} kW", power).c_str(), "");
            drawPlot("Moment obrotowy", w, 110.f, t, {}, "obr/min", "moment [Nm]", "");
            drawBench(w);
        } else if (m_kind == ComponentKind::Generator) {
            const double up = number("diesel.excitation_up_s", 5.0);
            const double down = number("diesel.excitation_down_s", 1.0);
            const double vhyp = number("diesel.hyperbola_speed_ms", 1.944);
            std::vector<std::pair<float, float>> rise, fall, force;
            for (int i = 0; i <= 40; ++i) {
                const double tt = 5.0 * i / 40.0 * std::max(1.0, up);
                rise.emplace_back(static_cast<float>(tt), static_cast<float>(up > 0.0 ? 1.0 - std::exp(-tt / up) : 1.0));
                fall.emplace_back(static_cast<float>(tt), static_cast<float>(down > 0.0 ? std::exp(-tt / down) : 0.0));
            }
            for (int i = 1; i <= 40; ++i) {
                const double v = 30.0 * i / 40.0;
                force.emplace_back(static_cast<float>(v), static_cast<float>(v <= vhyp ? 1.0 : vhyp / v));
            }
            drawPlot("Wzbudzenie: narastanie i opadanie", w, 200.f, rise, fall, "czas [s]", "narastanie", "opadanie");
            ImGui::Dummy({0.f, 8.f});
            drawPlot("Siła w funkcji prędkości (względna)", w, 200.f, force, {}, "prędkość [m/s]", "prąd, potem moc", "");
        } else {
            ImGui::TextWrapped("Skrzynia nie ma jeszcze parametrów do pokazania.");
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void ComponentEditor::draw() {
    if (!m_open) return;
    if (!m_scanned) scan();
    if (!m_pick.empty()) {
        for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
            if (m_entries[static_cast<std::size_t>(i)].name == m_pick) {
                m_selected = i;
                load(m_entries[static_cast<std::size_t>(i)].path);
            }
        }
        m_pick.clear();
    }
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float left = std::clamp(screen.x * 0.22f, 280.f, 380.f);
    const float right = std::clamp(screen.x * 0.28f, 340.f, 500.f);
    drawLibrary(left, screen.y);
    drawForm(left, screen.x - left - right, screen.y);
    drawCharts(screen.x - right, right, screen.y);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) m_open = false;
}

} // namespace game
