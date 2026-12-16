#include "component_editor.hpp"

#include "sound_synth.hpp"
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
        {"info.layout", "Konstrukcja", "Układ", "", 0, 0, 0, "Rzędowy, V (np. V60, V90) albo bokser.", true},
        {"info.stroke_cycle", "Konstrukcja", "Cykl pracy", "", 0, 0, 0, "2 albo 4 suwy.", true},
        {"info.cylinders", "Konstrukcja", "Liczba cylindrów", "", 1, 24, 8, "Zmienia model 3D i pojemność."},
        {"info.bore_mm", "Konstrukcja", "Średnica cylindra", "mm", 80, 600, 250, "Zmienia model 3D i pojemność."},
        {"info.stroke_mm", "Konstrukcja", "Skok tłoka", "mm", 80, 700, 270, "Zmienia ruch tłoków w modelu 3D, pojemność i prędkość tłoka."},
        {"info.rod_ratio", "Konstrukcja", "Długość korbowodu / promień korby", "", 2, 6, 3.4, "Typowo 3..4."},
        {"info.compression", "Konstrukcja", "Stopień sprężania", "", 8, 26, 14, "Typowo 12..22 dla diesla."},
        {"info.bmep_bar", "Konstrukcja", "Średnie ciśnienie użyteczne", "bar", 2, 32, 9, "Od niego zależy moc z konstrukcji."},
        {"info.aspiration", "Konstrukcja", "Doładowanie", "", 0, 0, 0, "Np. wolnossący, turbo, Roots.", true},
        {"info.mass_kg", "Ogólne", "Masa", "kg", 500, 30000, 7400, "Masa silnika (dane opisowe)."},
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

const std::vector<Field>& motorFields() {
    static const std::vector<Field> f{
        {"info.type", "Ogólne", "Typ", "", 0, 0, 0, "Np. szeregowy, komutatorowy.", true},
        {"info.poles", "Ogólne", "Bieguny", "", 2, 12, 4, "Dane opisowe (dźwięk).", false},
        {"info.power_kw", "Praca ciągła", "Moc", "kW", 50, 600, 173, "Moc ciągła na wale; ogranicza moc na szynie (liczba silników z pojazdu)."},
        {"info.voltage_v", "Praca ciągła", "Napięcie", "V", 100, 1500, 703, ""},
        {"info.current_a", "Praca ciągła", "Prąd", "A", 50, 1500, 272.5, ""},
        {"info.rated_rpm", "Praca ciągła", "Obroty", "obr/min", 100, 1500, 475, ""},
        {"info.efficiency", "Praca ciągła", "Sprawność", "", 0.5, 1, 0.9, ""},
        {"info.hour_power_kw", "Praca godzinna", "Moc", "kW", 0, 0, 0, "", true},
        {"info.hour_voltage_v", "Praca godzinna", "Napięcie", "V", 0, 0, 0, "", true},
        {"info.hour_current_a", "Praca godzinna", "Prąd", "A", 0, 0, 0, "", true},
        {"info.hour_rpm", "Praca godzinna", "Obroty", "obr/min", 0, 0, 0, "", true},
        {"info.hour_efficiency", "Praca godzinna", "Sprawność", "", 0, 0, 0, "", true},
        {"info.max_voltage_v", "Wartości graniczne", "Napięcie maksymalne", "V", 100, 2000, 800, "Napięcie prądnicy wyższe od tego daje ostrzeżenie."},
        {"info.start_current_a", "Wartości graniczne", "Prąd rozruchowy", "A", 100, 3000, 556, "Ogranicza prąd na wykresie i w stanowisku."},
        {"info.max_rpm", "Wartości graniczne", "Obroty maksymalne", "obr/min", 500, 4000, 2200, ""},
        {"diesel.continuous_current", "Cieplne", "Prąd ciągły / rozruchowy", "", 0.1, 1, 0.55, "Udział prądu rozruchowego, poniżej którego silnik się nie przegrzewa."},
        {"diesel.motor_rise_k", "Cieplne", "Przyrost temperatury", "K", 20, 250, 110, "Przy prądzie ciągłym."},
        {"diesel.motor_tau_s", "Cieplne", "Stała czasowa nagrzewania", "s", 30, 3000, 600, ""},
        {"diesel.motor_trip_c", "Cieplne", "Odcięcie trakcji", "°C", 80, 250, 160, ""},
        {"diesel.motor_reset_c", "Cieplne", "Powrót trakcji", "°C", 60, 220, 130, ""},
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
    return m_kind == ComponentKind::Engine ? engineFields() : m_kind == ComponentKind::Generator ? generatorFields() : m_kind == ComponentKind::TractionMotor ? motorFields() : gearboxFields();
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

double ComponentEditor::designPowerKw() const {
    constexpr double kPi = 3.14159265358979;
    const int cycle = number("info.stroke_cycle", 4.0) < 3.0 ? 2 : 4;
    const double n = std::round(std::clamp(number("info.cylinders", 8.0), 1.0, 24.0));
    const double bore = std::max(10.0, number("info.bore_mm", 250.0));
    const double stroke = std::max(10.0, number("info.stroke_mm", 270.0));
    const double bmep = std::max(0.0, number("info.bmep_bar", 9.0));
    const double rpm = std::max(100.0, number("diesel.max_rpm", 1000.0));
    const double litres = kPi / 4.0 * bore * bore * stroke * 1e-6 * n;
    return bmep * 1e5 * litres * 1e-3 * (rpm / 60.0) / (cycle == 4 ? 2.0 : 1.0) / 1000.0;
}

void ComponentEditor::writeDerivedPower() {
    if (m_kind != ComponentKind::Engine) return;
    const std::string value = std::format("{:.0f}", designPowerKw());
    const std::string line = "info.power_kw = " + value + "  # wyliczone z konstrukcji (cylindry, wymiary, ciśnienie, obroty)";
    for (std::string& raw : m_lines) {
        const std::string body = trim(raw.substr(0, raw.find('#')));
        const std::size_t eq = body.find('=');
        if (eq != std::string::npos && trim(body.substr(0, eq)) == "info.power_kw") {
            if (raw != line) {
                raw = line;
                m_dirty = true;
            }
            return;
        }
    }
    m_lines.push_back(line);
    m_dirty = true;
}

void ComponentEditor::set(const std::string& key, const std::string& value) {
    for (std::string& raw : m_lines) {
        const std::size_t hash = raw.find('#');
        const std::string body = trim(raw.substr(0, hash));
        const std::size_t eq = body.find('=');
        if (eq == std::string::npos || trim(body.substr(0, eq)) != key) continue;
        raw = key + " = " + value + (hash == std::string::npos ? std::string{} : "  " + raw.substr(hash));
        m_dirty = true;
        if (m_kind == ComponentKind::Engine && key != "info.power_kw") writeDerivedPower();
        return;
    }
    m_lines.push_back(key + " = " + value + "  # ASSUMPTION szacunek (edytor)");
    m_dirty = true;
    if (m_kind == ComponentKind::Engine && key != "info.power_kw") writeDerivedPower();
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
    writeDerivedPower();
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
        const char* tabs[] = {"Silniki", "Prądnice", "Skrzynie", "Silniki trakcyjne"};
        const ComponentKind kinds[] = {ComponentKind::Engine, ComponentKind::Generator, ComponentKind::Gearbox, ComponentKind::TractionMotor};
        const float tw = (width - 40.f - 6.f) / 2.f;
        for (int i = 0; i < 4; ++i) {
            if (i % 2) ImGui::SameLine(0.f, 6.f);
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
        if (ui::textLink("Zamknij (Esc)")) close();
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
            if (m_kind != ComponentKind::Gearbox) {
                ImGui::TextUnformatted("Dźwięk");
                const std::string cur = get("sounds");
                const std::string shown = cur == kGeneratedSounds ? "(generowany z konstrukcji)" : cur.empty() ? "(brak)" : cur;
                ImGui::SetNextItemWidth(inner);
                if (ImGui::BeginCombo("##sounds", shown.c_str())) {
                    if (ImGui::Selectable("(generowany z konstrukcji)", cur == kGeneratedSounds)) set("sounds", kGeneratedSounds);
                    if (m_kind == ComponentKind::Engine) {
                        for (const std::string& p : soundPacks()) {
                            if (ImGui::Selectable(p.c_str(), p == cur)) set("sounds", p);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::TextDisabled(m_kind == ComponentKind::Engine      ? "Generowany dźwięk: z liczby cylindrów, cyklu, obrotów i doładowania. Słychać go na stanowisku i w Lokomotywowni."
                                    : m_kind == ComponentKind::Generator ? "Generowany dźwięk prądnicy: świst zależny od obrotów znamionowych (info.poles = liczba biegunów, domyślnie 8)."
                                                                         : "Generowany dźwięk silnika trakcyjnego: świst przekładni z obrotów znamionowych.");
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
                    const std::string key = f.key;
                    if (key == "info.layout") {
                        for (const char* l : {"rzędowy", "V60", "V90", "bokser"}) {
                            if (ImGui::SmallButton(l)) set(f.key, l);
                            ImGui::SameLine();
                        }
                        ImGui::NewLine();
                    } else if (key == "info.stroke_cycle") {
                        for (const char* c : {"2", "4"}) {
                            if (ImGui::SmallButton(c[0] == '2' ? "2-suw" : "4-suw")) set(f.key, c);
                            ImGui::SameLine();
                        }
                        ImGui::NewLine();
                    }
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

void ComponentEditor::silence() {
    if (m_audio) {
        for (const Voice& v : m_voices) m_audio->unload(v.id);
        for (const te::audio::SoundId id : {m_stopSnd, m_turboSnd, m_genSnd, m_motSnd}) {
            if (id != te::audio::kNoSound) m_audio->unload(id);
        }
    }
    m_voices.clear();
    m_stopSnd = m_turboSnd = m_genSnd = m_motSnd = te::audio::kNoSound;
    m_prevText.clear();
    m_prevRunning = false;
}

// Generates the sound pack of the component as edited now and loads it for the bench (only when the text changed).
void ComponentEditor::refreshPreviewSounds(ComponentKind kind) {
    if (!m_audio || !m_audio->ok() || m_kind != kind) return;
    std::string text;
    for (const std::string& l : m_lines) text += l + '\n';
    if (text == m_prevText || ImGui::IsAnyItemActive()) return;
    silence();
    m_prevText = text;
    auto def = te::dyn::parseEngineDef(text, kind);
    if (!def) return;
    const fs::path pack = generatedSoundPack(m_dir, def.value(), kind);
    if (pack.empty()) return;
    std::ifstream in(pack / "sounds.txt");
    for (std::string line; std::getline(in, line);) {
        std::istringstream ss(line);
        std::string what, a, b;
        ss >> what >> a >> b;
        const auto load = [&](const std::string& file, bool loop) {
            auto id = m_audio->load(pack / "sounds" / file, loop);
            if (!id) return te::audio::kNoSound;
            m_audio->setSpatial(id.value(), false);
            return id.value();
        };
        if (what == "engine" && !b.empty()) {
            const te::audio::SoundId id = load(b, true);
            if (id != te::audio::kNoSound) m_voices.push_back({std::atof(a.c_str()), id});
        } else if (what == "engine_stop") {
            m_stopSnd = load(a, false);
        } else if (what == "turbo") {
            m_turboSnd = load(a, true);
        } else if (what == "generator") {
            m_genSnd = load(a, true);
        } else if (what == "motor") {
            m_motSnd = load(a, true);
        }
    }
}

void ComponentEditor::playEngineSound(double rpm, bool running, double load) {
    if (!m_audio) return;
    const bool on = m_sound && running;
    std::size_t best = m_voices.size();
    double bestDist = 1e18;
    for (std::size_t i = 0; i < m_voices.size(); ++i) {
        const double d = std::fabs(m_voices[i].rpm - rpm);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    for (std::size_t i = 0; i < m_voices.size(); ++i) {
        const te::audio::SoundId id = m_voices[i].id;
        if (on && i == best) {
            m_audio->setPitch(id, static_cast<float>(std::clamp(rpm / std::max(1.0, m_voices[i].rpm), 0.4, 2.2)));
            m_audio->setVolume(id, 0.55f);
            if (!m_audio->playing(id)) m_audio->play(id);
        } else if (m_audio->playing(id)) {
            m_audio->stop(id);
        }
    }
    if (m_turboSnd != te::audio::kNoSound) {
        if (on) {
            m_audio->setVolume(m_turboSnd, static_cast<float>(0.12 + 0.2 * load));
            m_audio->setPitch(m_turboSnd, static_cast<float>(0.7 + rpm / 1500.0));
            if (!m_audio->playing(m_turboSnd)) m_audio->play(m_turboSnd);
        } else if (m_audio->playing(m_turboSnd)) {
            m_audio->stop(m_turboSnd);
        }
    }
    if (m_prevRunning && !running && m_sound && m_stopSnd != te::audio::kNoSound) {
        m_audio->setVolume(m_stopSnd, 0.55f);
        m_audio->play(m_stopSnd);
    }
    m_prevRunning = running;
}

void ComponentEditor::playGeneratorSound(double rpm, double rated, double level) {
    if (!m_audio || m_genSnd == te::audio::kNoSound) return;
    if (m_sound && level > 0.01 && rpm > 1.0) {
        m_audio->setPitch(m_genSnd, static_cast<float>(std::clamp(rpm / std::max(1.0, rated), 0.2, 1.6)));
        m_audio->setVolume(m_genSnd, static_cast<float>(std::clamp(level, 0.0, 1.0) * 0.5));
        if (!m_audio->playing(m_genSnd)) m_audio->play(m_genSnd);
    } else if (m_audio->playing(m_genSnd)) {
        m_audio->stop(m_genSnd);
    }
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

namespace {

double leadingNumber(const std::string& text, double fallback) {
    const char* b = text.c_str();
    char* e = nullptr;
    const double x = std::strtod(b, &e);
    return e != b && std::isfinite(x) ? x : fallback;
}

// One cylinder with piston, rod and crank. `axis` = angle of the cylinder axis (radians, 0 = up), `phase` = crank angle.
void drawCylinderUnit(ImDrawList* dl, ImVec2 c, float axis, double crank, float scale, ImU32 gas, ImU32 outline) {
    const float r = 14.f * scale, l = 3.4f * r, bore = 11.f * scale, head = r + l + 6.f * scale;
    const float ca = std::cos(axis), sa = std::sin(axis);
    auto at = [&](float along, float across) { return ImVec2{c.x + sa * along + ca * across, c.y - ca * along + sa * across}; };
    const float a = static_cast<float>(crank);
    const float pin_x = r * std::sin(a), pin_y = r * std::cos(a);
    const ImVec2 pin{c.x + pin_x, c.y + pin_y};
    const float pa = r * std::cos(a) + std::sqrt(std::max(0.f, l * l - r * r * std::sin(a) * std::sin(a)));
    const float pos = pa;
    // Cylinder liner and gas.
    dl->AddQuadFilled(at(r + 4.f * scale, -bore), at(r + 4.f * scale, bore), at(head, bore), at(head, -bore), IM_COL32(28, 40, 66, 255));
    const float top = r + l + 2.f * scale;
    dl->AddQuadFilled(at(pos + 4.f * scale, -bore + 2.f), at(pos + 4.f * scale, bore - 2.f), at(top + 2.f, bore - 2.f), at(top + 2.f, -bore + 2.f), gas);
    dl->AddQuad(at(r + 4.f * scale, -bore), at(r + 4.f * scale, bore), at(head, bore), at(head, -bore), outline, 1.5f);
    // Piston head, rod, crank.
    const ImVec2 pist = at(pos, 0.f);
    dl->AddQuadFilled(at(pos - 4.f * scale, -bore + 1.f), at(pos - 4.f * scale, bore - 1.f), at(pos + 4.f * scale, bore - 1.f), at(pos + 4.f * scale, -bore + 1.f), IM_COL32(210, 214, 220, 255));
    dl->AddLine(pist, pin, IM_COL32(154, 160, 166, 255), 3.f * scale + 1.f);
    dl->AddCircle(c, r, IM_COL32(70, 100, 150, 255), 24, 2.f);
    dl->AddLine(c, pin, IM_COL32(242, 194, 0, 255), 3.f);
    dl->AddCircleFilled(pin, 3.f * scale + 1.f, IM_COL32(242, 194, 0, 255));
    dl->AddCircleFilled(c, 3.f, IM_COL32(244, 244, 239, 255));
}

// Stroke of a cylinder: 0 intake, 1 compression, 2 power, 3 exhaust (two-stroke: 2 = power half, 0 = scavenging).
int strokeOf(double crankDeg, double offsetDeg, int cycle) {
    double d = std::fmod(crankDeg - offsetDeg, cycle == 2 ? 360.0 : 720.0);
    if (d < 0.0) d += cycle == 2 ? 360.0 : 720.0;
    if (cycle == 2) return d < 180.0 ? 2 : 1; // down = power/scavenging, up = compression
    return static_cast<int>(d / 180.0);
}

ImU32 strokeColor(int stroke, bool running) {
    if (!running) return IM_COL32(48, 62, 92, 255);
    switch (stroke) {
    case 0: return IM_COL32(80, 150, 220, 255);
    case 1: return IM_COL32(220, 200, 90, 255);
    case 2: return IM_COL32(235, 110, 40, 255);
    default: return IM_COL32(130, 130, 130, 255);
    }
}

} // namespace

namespace {

struct V3 {
    float x, y, z;
};

V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross3(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 norm3(V3 a) {
    const float l = std::sqrt(dot3(a, a));
    return l > 1e-6f ? a * (1.f / l) : V3{0.f, 1.f, 0.f};
}

struct Face {
    ImVec2 p[4];
    int n = 4;
    float depth = 0.f;
    int layer = 0;
    ImU32 col = 0;
};

// Software renderer: rotating view of the generated engine, flat-shaded quads sorted back to front.
struct Scene {
    float yaw = 0.f, pitch = 0.f, scale = 1.f;
    ImVec2 centre{};
    std::vector<Face> faces;

    V3 view(V3 v) const {
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        const V3 a{v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy};
        return {a.x, a.y * cp - a.z * sp, a.y * sp + a.z * cp};
    }
    ImVec2 project(V3 w) const { return {centre.x + w.x * scale, centre.y - w.y * scale}; }

    void quad(V3 a, V3 b, V3 c, V3 d, ImU32 base, int layer, bool cullBack = true, int alpha = 255) {
        const V3 wa = view(a), wb = view(b), wc = view(c), wd = view(d);
        const V3 nrm = norm3(cross3(wb - wa, wd - wa));
        if (cullBack && nrm.z < 0.f) return;
        const float light = 0.3f + 0.7f * std::max(0.f, dot3(nrm, norm3({-0.4f, 0.7f, 0.6f})));
        const int r = std::min(255, static_cast<int>((base & 0xFF) * light));
        const int g = std::min(255, static_cast<int>(((base >> 8) & 0xFF) * light));
        const int bl = std::min(255, static_cast<int>(((base >> 16) & 0xFF) * light));
        Face f;
        f.p[0] = project(wa);
        f.p[1] = project(wb);
        f.p[2] = project(wc);
        f.p[3] = project(wd);
        f.depth = (wa.z + wb.z + wc.z + wd.z) * 0.25f;
        f.layer = layer;
        f.col = IM_COL32(r, g, bl, alpha);
        faces.push_back(f);
    }

    void prism(V3 p0, V3 p1, float radius, int sides, ImU32 col, int layer = 0, bool caps = true, int alpha = 255) {
        const V3 ax = norm3(p1 - p0);
        const V3 helper = std::fabs(ax.y) < 0.9f ? V3{0.f, 1.f, 0.f} : V3{1.f, 0.f, 0.f};
        const V3 u = norm3(cross3(ax, helper));
        const V3 v = cross3(ax, u);
        for (int i = 0; i < sides; ++i) {
            const float a0 = 6.2831853f * i / sides, a1 = 6.2831853f * (i + 1) / sides;
            const V3 o0 = u * std::cos(a0) * radius + v * std::sin(a0) * radius;
            const V3 o1 = u * std::cos(a1) * radius + v * std::sin(a1) * radius;
            quad(p0 + o0, p0 + o1, p1 + o1, p1 + o0, col, layer, true, alpha);
        }
        if (caps) {
            for (int i = 0; i + 2 < sides; i += 1) {
                const float a0 = 0.f, a1 = 6.2831853f * (i + 1) / sides, a2 = 6.2831853f * (i + 2) / sides;
                auto pt = [&](V3 base, float a) { return base + u * std::cos(a) * radius + v * std::sin(a) * radius; };
                quad(pt(p1, a0), pt(p1, a1), pt(p1, a2), pt(p1, a2), col, layer, true, alpha);
                quad(pt(p0, a0), pt(p0, a2), pt(p0, a1), pt(p0, a1), col, layer, true, alpha);
            }
        }
    }

    void box(V3 lo, V3 hi, ImU32 col, int layer = 0) {
        const V3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                         {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
        quad(c[0], c[3], c[2], c[1], col, layer);
        quad(c[4], c[5], c[6], c[7], col, layer);
        quad(c[0], c[4], c[7], c[3], col, layer);
        quad(c[1], c[2], c[6], c[5], col, layer);
        quad(c[3], c[7], c[6], c[2], col, layer);
        quad(c[0], c[1], c[5], c[4], col, layer);
    }

    void flush(ImDrawList* dl) {
        std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.layer != b.layer ? a.layer < b.layer : a.depth < b.depth; });
        for (const Face& f : faces) {
            dl->AddConvexPolyFilled(f.p, f.n, f.col);
            if (f.layer == 0) dl->AddPolyline(f.p, f.n, IM_COL32(8, 14, 28, 120), 1.f, ImDrawFlags_Closed);
        }
        faces.clear();
    }
};

} // namespace

void ComponentEditor::drawDesign(float) {
    ui::heading("Konstrukcja silnika");
    const int cycle = number("info.stroke_cycle", 4.0) < 3.0 ? 2 : 4;
    const double n = std::round(std::clamp(number("info.cylinders", 8.0), 1.0, 24.0));
    const double bore = std::max(10.0, number("info.bore_mm", 250.0));
    const double stroke = std::max(10.0, number("info.stroke_mm", 270.0));
    const double bmep = std::max(0.0, number("info.bmep_bar", 9.0));
    const double rpm = std::max(100.0, number("diesel.max_rpm", 1000.0));
    const double comp = number("info.compression", 14.0);
    constexpr double kPi = 3.14159265358979;
    const double perCyl = kPi / 4.0 * bore * bore * stroke * 1e-6; // litres
    const double total = perCyl * n;
    const double powerKw = designPowerKw();
    const double torque = powerKw * 1000.0 / (rpm * 2.0 * kPi / 60.0);
    const double pistonSpeed = 2.0 * stroke * 1e-3 * rpm / 60.0;
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(242, 194, 0, 255));
    ImGui::Text("Moc znamionowa: %.0f kW (%.0f KM) przy %.0f obr/min", powerKw, powerKw * 1.35962, rpm);
    ImGui::PopStyleColor();
    ImGui::Text("Moment: %.0f Nm, pojemność skokowa %.1f l (%.2f l na cylinder)", torque, total, perCyl);
    ImGui::Text("Moc jednostkowa: %.1f kW/l, stosunek skok/średnica %.2f", total > 0.0 ? powerKw / total : 0.0, stroke / bore);
    ImGui::Text("Średnia prędkość tłoka: %.1f m/s", pistonSpeed);
    if (pistonSpeed > 11.0) ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "Za szybki tłok dla silnika trakcyjnego (powyżej ok. 11 m/s): zużycie, awarie.");
    else if (pistonSpeed > 9.0) ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "Wysoka prędkość tłoka (powyżej ok. 9 m/s).");
    if (comp < 12.0 || comp > 22.0) ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "Stopień sprężania %.1f poza typowym 12..22 dla diesla.", comp);
    if (bmep > (cycle == 2 ? 8.0 : 24.0)) ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "Wysokie średnie ciśnienie użyteczne: wymaga doładowania.");
    ImGui::TextDisabled("Moc wynika z konstrukcji: zmień cylindry, wymiary, ciśnienie albo obroty.");
    ImGui::Dummy({0.f, 6.f});
}

void ComponentEditor::drawEngine3D(float width, double rpm, bool running) {
    ui::heading("Model 3D silnika (generowany z danych)");
    const std::string layout = lowered(get("info.layout"));
    const int cycle = number("info.stroke_cycle", 4.0) < 3.0 ? 2 : 4;
    const bool opposed = layout.find("bok") != std::string::npos || layout.find("opp") != std::string::npos || layout.find("przeciw") != std::string::npos;
    const bool vee = !opposed && layout.find('v') != std::string::npos && layout.find("rz") == std::string::npos;
    int n = static_cast<int>(number("info.cylinders", 0.0));
    if (n < 1) n = vee ? 8 : opposed ? 4 : 6;
    n = std::clamp(n, 1, 24);
    double vAngle = opposed ? 180.0 : vee ? 60.0 : 0.0;
    if (vee) {
        const auto pos = layout.find_first_of("0123456789");
        if (pos != std::string::npos) vAngle = std::clamp(std::atof(layout.c_str() + pos), 20.0, 120.0);
    }
    const bool banks = vee || opposed;
    const int throws = banks ? std::max(1, (n + 1) / 2) : n;
    const float stroke = static_cast<float>(std::clamp(number("info.stroke_mm", 270.0), 10.0, 2000.0));
    const float boreMm = static_cast<float>(std::clamp(number("info.bore_mm", 250.0), 10.0, 2000.0));
    const float r = 1.f;
    const float bore = (stroke > 0.f && boreMm > 0.f ? boreMm / stroke * 2.f : 1.7f) * r;
    const float rod = static_cast<float>(std::clamp(number("info.rod_ratio", 3.4), 1.8, 6.0)) * r;
    const float pitch = bore * (banks ? 1.55f : 1.3f);
    const float len = pitch * throws;
    const float halfBank = static_cast<float>(vAngle * 3.14159265 / 360.0);

    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float h = 300.f;
    ImGui::InvisibleButton("##eng3d", {width, h});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.f)) {
        m_yaw += ImGui::GetIO().MouseDelta.x * 0.01f;
        m_pitch = std::clamp(m_pitch + ImGui::GetIO().MouseDelta.y * 0.01f, -1.2f, 1.2f);
        m_autoSpin = false;
    } else if (m_autoSpin) {
        m_yaw += dt * 0.25f;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) m_autoSpin = true;
    m_crank = std::fmod(m_crank + (running ? rpm : 0.0) * 6.0 * static_cast<double>(dt) / m_slow, 720.0);

    dl->AddRectFilled(o, {o.x + width, o.y + h}, IM_COL32(12, 24, 46, 255));
    dl->PushClipRect(o, {o.x + width, o.y + h}, true);
    Scene sc;
    sc.yaw = m_yaw;
    sc.pitch = m_pitch;
    const float topY = r + rod + bore * 0.5f;
    const float radius = std::sqrt(len * len * 0.25f + topY * topY + bore * bore);
    sc.scale = std::min(width, h * 1.25f) * 0.42f / std::max(radius, 4.f);
    sc.centre = {o.x + width * 0.5f, o.y + h * 0.58f};
    const float x0 = -len * 0.5f;
    const ImU32 steel = IM_COL32(176, 182, 192, 255), blockCol = IM_COL32(64, 92, 140, 255), crankCol = IM_COL32(242, 194, 0, 255);
    // Crankcase and crankshaft.
    sc.box({x0 - 0.2f, -r * 1.7f, -bore * 1.3f}, {-x0 + 0.2f, -r * 0.7f, bore * 1.3f}, blockCol);
    sc.prism({x0 - 0.5f, 0.f, 0.f}, {-x0 + 0.5f, 0.f, 0.f}, 0.28f * r, 10, steel);
    const double cycleDeg = cycle == 2 ? 360.0 : 720.0;
    for (int j = 0; j < throws; ++j) {
        const float xc = x0 + pitch * (j + 0.5f);
        const double offset = banks ? cycleDeg * j / std::max(1, throws) : cycleDeg * j / n;
        const double theta = (m_crank - offset) * 3.14159265 / 180.0;
        const float ty = r * static_cast<float>(std::cos(theta)), tz = r * static_cast<float>(std::sin(theta));
        sc.prism({xc - pitch * 0.2f, ty, tz}, {xc + pitch * 0.2f, ty, tz}, 0.2f * r, 8, crankCol);
        sc.prism({xc - pitch * 0.2f, 0.f, 0.f}, {xc - pitch * 0.2f, ty, tz}, 0.16f * r, 6, crankCol);
        sc.prism({xc + pitch * 0.2f, 0.f, 0.f}, {xc + pitch * 0.2f, ty, tz}, 0.16f * r, 6, crankCol);
        const int perThrow = banks ? 2 : 1;
        for (int b = 0; b < perThrow; ++b) {
            const int k = banks ? 2 * j + b : j;
            if (k >= n) continue;
            const float a = banks ? (b == 0 ? -halfBank : halfBank) : 0.f;
            const float phi = static_cast<float>(theta) - a;
            const float dist = r * std::cos(phi) + std::sqrt(std::max(0.f, rod * rod - r * r * std::sin(phi) * std::sin(phi)));
            const V3 axis{0.f, std::cos(a), std::sin(a)};
            const float xo = banks ? (b == 0 ? -1.f : 1.f) * pitch * 0.15f : 0.f;
            const V3 base{xc + xo, 0.f, 0.f};
            const V3 pin{xc + xo, ty, tz};
            const V3 pistonPos = base + axis * dist;
            const double stDeg = m_crank - offset - (b == 1 ? vAngle : 0.0);
            const ImU32 gas = running ? strokeColor(strokeOf(stDeg, 0.0, cycle), true) : IM_COL32(48, 62, 92, 255);
            // Rod, piston, liner (translucent, coloured by stroke).
            sc.prism(pin, pistonPos, 0.12f * r, 6, steel);
            sc.prism(pistonPos - axis * (bore * 0.22f), pistonPos + axis * (bore * 0.12f), bore * 0.46f, 10, IM_COL32(220, 224, 230, 255));
            const float top = r + rod + bore * 0.35f;
            const float gasFrom = dist + bore * 0.12f;
            if (top > gasFrom) sc.prism(base + axis * gasFrom, base + axis * top, bore * 0.47f, 10, gas, 1, true, running ? 150 : 90);
            sc.prism(base + axis * (r * 0.9f), base + axis * (top + 0.05f), bore * 0.52f, 10, IM_COL32(110, 130, 170, 255), 1, false, 70);
            sc.prism(base + axis * (top + 0.05f), base + axis * (top + 0.25f * bore), bore * 0.55f, 10, IM_COL32(90, 110, 150, 255));
        }
    }
    sc.flush(dl);
    dl->PopClipRect();
    const std::string label = std::format("{} cyl., {}, {}-suw, skok {:.0f} mm", n, opposed ? "bokser" : vee ? std::format("V{:.0f}", vAngle) : "rzędowy", cycle, stroke);
    dl->AddText({o.x + 8.f, o.y + 6.f}, IM_COL32(154, 160, 166, 255), label.c_str());
    dl->AddText({o.x + 8.f, o.y + h - 20.f}, IM_COL32(154, 160, 166, 255), "Przeciągnij myszą: obrót. Dwuklik: automatyczny obrót.");
}

void ComponentEditor::drawEngineView(float width, bool running) {
    ui::heading("Układ korbowy");
    const std::string layout = lowered(get("info.layout"));
    const int cycle = number("info.stroke_cycle", 4.0) < 3.0 ? 2 : 4;
    const bool vee = layout.find('v') != std::string::npos && layout.find("rz") == std::string::npos;
    const bool opposed = layout.find("bok") != std::string::npos || layout.find("opp") != std::string::npos || layout.find("przeciw") != std::string::npos;
    int n = static_cast<int>(number("info.cylinders", 0.0));
    if (n < 1) n = vee ? 8 : opposed ? 4 : 6;
    n = std::clamp(n, 1, 24);
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##slow", &m_slow, 1.f, 200.f, "zwolnienie x%.0f", ImGuiSliderFlags_Logarithmic);
    const double crankDeg = m_crank;

    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 outline = IM_COL32(70, 100, 150, 255);
    const float h = 150.f;
    dl->AddRectFilled(o, {o.x + width, o.y + h}, IM_COL32(12, 24, 46, 255));
    if (vee || opposed) {
        double vAngle = opposed ? 180.0 : 60.0;
        const auto pos = layout.find_first_of("0123456789");
        if (!opposed && pos != std::string::npos) vAngle = std::clamp(std::atof(layout.c_str() + pos), 20.0, 120.0);
        const float half = static_cast<float>(vAngle * 3.14159265 / 360.0);
        const ImVec2 c{o.x + width * 0.5f, o.y + h - 38.f};
        const double crank = crankDeg * 3.14159265 / 180.0;
        drawCylinderUnit(dl, c, -half, crank, 1.0f, strokeColor(strokeOf(crankDeg, 0.0, cycle), running), outline);
        drawCylinderUnit(dl, c, half, crank + vAngle * 3.14159265 / 180.0, 1.0f, strokeColor(strokeOf(crankDeg, 360.0 * 0.5, cycle), running), outline);
        const std::string label = std::format("{} cylindrów, {}{}, {}-suw", n, opposed ? "przeciwległe" : "V", opposed ? "" : std::format("{:.0f}", vAngle), cycle);
        dl->AddText({o.x + 8.f, o.y + 6.f}, IM_COL32(154, 160, 166, 255), label.c_str());
    } else {
        const int shown = std::min(n, 12);
        const float cell = width / static_cast<float>(shown);
        const float scale = std::clamp(cell / 56.f, 0.35f, 1.0f);
        for (int i = 0; i < shown; ++i) {
            const double offset = (cycle == 2 ? 360.0 : 720.0) * i / n;
            const double crank = (crankDeg - offset) * 3.14159265 / 180.0;
            drawCylinderUnit(dl, {o.x + cell * (i + 0.5f), o.y + h - 20.f - 14.f * scale}, 0.f, crank, scale, strokeColor(strokeOf(crankDeg, offset, cycle), running), outline);
        }
        const std::string label = std::format("{} cylindrów, rzędowy, {}-suw", n, cycle);
        dl->AddText({o.x + 8.f, o.y + 6.f}, IM_COL32(154, 160, 166, 255), label.c_str());
    }
    // Firing lamps: one per cylinder, lit in the power stroke.
    const float lamp = std::min(14.f, (width - 16.f) / static_cast<float>(n) - 2.f);
    for (int i = 0; i < n; ++i) {
        const double offset = (cycle == 2 ? 360.0 : 720.0) * i / n;
        const bool fire = running && strokeOf(crankDeg, offset, cycle) == 2;
        dl->AddCircleFilled({o.x + 12.f + (lamp + 2.f) * i + lamp * 0.5f, o.y + h - 8.f}, lamp * 0.4f, fire ? IM_COL32(235, 110, 40, 255) : IM_COL32(40, 54, 84, 255));
    }
    ImGui::Dummy({width, h});
    ImGui::TextDisabled("Niebieski: ssanie, żółty: sprężanie, pomarańczowy: praca, szary: wydech.");
}

void ComponentEditor::playMotorSound(double rpm, double rated, double level) {
    if (!m_audio || m_motSnd == te::audio::kNoSound) return;
    if (m_sound && level > 0.01 && rpm > 1.0) {
        m_audio->setPitch(m_motSnd, static_cast<float>(std::clamp(rpm / std::max(1.0, rated), 0.2, 3.0)));
        m_audio->setVolume(m_motSnd, static_cast<float>(std::clamp(level, 0.0, 1.0) * 0.5));
        if (!m_audio->playing(m_motSnd)) m_audio->play(m_motSnd);
    } else if (m_audio->playing(m_motSnd)) {
        m_audio->stop(m_motSnd);
    }
}

namespace {

// Series-wound DC motor from its nameplate: n ~ U / I, torque ~ I^1.6 (saturation), current limited to the starting current.
struct MotorModel {
    double un = 600.0, in = 300.0, nn = 500.0, imax = 600.0, nmax = 2000.0, tn = 1000.0;
    double torqueAt(double current) const { return tn * std::pow(std::max(0.0, current) / in, 1.6); }
    double currentFor(double torque) const { return in * std::pow(std::max(0.0, torque) / tn, 1.0 / 1.6); }
    double rpmAt(double volts, double current) const { return std::min(nmax, nn * (volts / un) * (in / std::max(1.0, current))); }
};

} // namespace

void ComponentEditor::drawMotorBench(float width) {
    ui::heading("Stanowisko prób silnika trakcyjnego");
    refreshPreviewSounds(ComponentKind::TractionMotor);
    MotorModel m;
    m.un = std::max(50.0, number("info.voltage_v", 600.0));
    m.in = std::max(10.0, number("info.current_a", 300.0));
    m.nn = std::max(50.0, number("info.rated_rpm", 500.0));
    m.imax = std::max(m.in, number("info.start_current_a", 2.0 * m.in));
    m.nmax = std::max(m.nn, number("info.max_rpm", 2000.0));
    const double power = number("info.power_kw", 100.0);
    m.tn = power * 1000.0 / (m.nn * 2.0 * 3.14159265 / 60.0);
    const double maxV = std::max(m.un, number("info.max_voltage_v", m.un));
    const double contShare = number("diesel.continuous_current", 0.5);
    const double rise = number("diesel.motor_rise_k", 110.0), tau = std::max(1.0, number("diesel.motor_tau_s", 600.0));
    const double trip = number("diesel.motor_trip_c", 160.0), reset = number("diesel.motor_reset_c", 130.0);
    if (ui::tile(m_sound ? "Dźwięk generowany: włączony" : "Dźwięk generowany: wyłączony", width, 28.f, m_sound)) m_sound = !m_sound;
    if (m_motVolt <= 0.f) m_motVolt = static_cast<float>(m.un);
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##mvolt", &m_motVolt, 0.f, static_cast<float>(maxV), "napięcie %.0f V");
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##mload", &m_motLoad, 0.f, 2.f, "obciążenie (moment znamionowy = 1.0) %.2f");
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##mspeed", &m_motSpeedUp, 1.f, 100.f, "przyspieszenie czasu x%.0f", ImGuiSliderFlags_Logarithmic);
    double dt = std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 0.1) * m_motSpeedUp;
    const double torque = m_motLoad * m.tn;
    const double current = m_motTripped ? 0.0 : std::min(m.imax, std::max(0.15 * m.in, m.currentFor(torque)));
    const double rpm = m_motTripped || m_motVolt < 1.f ? 0.0 : m.rpmAt(static_cast<double>(m_motVolt), std::max(1.0, current));
    const double shown = m.torqueAt(current);
    const double contCurrent = contShare * m.imax;
    const double target = 20.0 + rise * std::pow(current / std::max(1.0, contCurrent), 2.0);
    for (double left = dt; left > 1e-9;) {
        const double h = std::min(left, 1.0);
        m_motTemp += (target - m_motTemp) * (1.0 - std::exp(-h / tau));
        left -= h;
    }
    m_motTime += dt;
    if (m_motTemp >= trip) m_motTripped = true;
    if (m_motTripped && m_motTemp <= reset) m_motTripped = false;
    if (m_motTime - m_motLast > 2.0 * m_motSpeedUp * 0.1 || m_motTime < m_motLast) {
        m_motLast = m_motTime;
        m_traceMotRpm.push_back(static_cast<float>(rpm));
        m_traceMotTemp.push_back(static_cast<float>(m_motTemp));
        if (m_traceMotRpm.size() > 240) {
            m_traceMotRpm.erase(m_traceMotRpm.begin());
            m_traceMotTemp.erase(m_traceMotTemp.begin());
        }
    }
    playMotorSound(rpm, m.nn, current / m.in);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float radius = std::min(width / 4.f - 6.f, 52.f);
    const float cy = o.y + radius + 8.f;
    drawDial(o.x + width * 0.125f, cy, radius, static_cast<float>(rpm / m.nmax), 1.01f, "obr/min", std::format("{:.0f}", rpm).c_str());
    drawDial(o.x + width * 0.375f, cy, radius, static_cast<float>(current / m.imax), static_cast<float>(contCurrent / m.imax), "prąd A", std::format("{:.0f}", current).c_str());
    drawDial(o.x + width * 0.625f, cy, radius, static_cast<float>((m_motTemp - 20.0) / std::max(1.0, trip - 20.0)), static_cast<float>((reset - 20.0) / std::max(1.0, trip - 20.0)), "temp. °C", std::format("{:.0f}", m_motTemp).c_str());
    drawDial(o.x + width * 0.875f, cy, radius, static_cast<float>(shown * rpm * 2.0 * 3.14159265 / 60.0 / std::max(1.0, power * 1000.0) / 2.0), 0.5f, "moc kW", std::format("{:.0f}", shown * rpm * 2.0 * 3.14159265 / 60.0 / 1000.0).c_str());
    ImGui::Dummy({width, radius * 2.f + 40.f});
    if (m_motTripped) ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "Przegrzanie: trakcja odcięta do ostygnięcia poniżej %.0f °C", reset);
    else if (current > contCurrent) ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "Prąd powyżej ciągłego (%.0f A): silnik się nagrzewa", contCurrent);
    std::vector<std::pair<float, float>> r, t;
    for (std::size_t i = 0; i < m_traceMotRpm.size(); ++i) {
        r.emplace_back(static_cast<float>(i), m_traceMotRpm[i]);
        t.emplace_back(static_cast<float>(i), m_traceMotTemp[i] * static_cast<float>(m.nmax / std::max(1.0, trip)));
    }
    drawPlot("Przebieg w czasie", width, 110.f, r, t, "czas", "obroty", "temperatura (skala)");
}

void ComponentEditor::drawGeneratorBench(float width) {
    ui::heading("Stanowisko prób prądnicy");
    const double rated = std::max(100.0, number("info.rated_rpm", 1000.0));
    const double uNom = leadingNumber(get("info.voltage_v"), 0.0);
    const double iNom = leadingNumber(get("info.current_a"), 0.0);
    const double pNom = number("info.power_kw", 0.0);
    const double up = number("diesel.excitation_up_s", 5.0);
    const double down = number("diesel.excitation_down_s", 1.0);
    const double vhyp = std::max(0.01, number("diesel.hyperbola_speed_ms", 1.944));
    const float half = (width - 6.f) / 2.f;
    refreshPreviewSounds(ComponentKind::Generator);
    if (ui::tile(m_sound ? "Dźwięk generowany: włączony" : "Dźwięk generowany: wyłączony", width, 28.f, m_sound)) m_sound = !m_sound;
    if (ui::tile("Wzbudzenie", half, 30.f, m_genOn)) m_genOn = !m_genOn;
    ImGui::SameLine(0.f, 6.f);
    if (ui::tile("Zeruj", half, 30.f)) {
        m_genExc = 0.0;
        m_traceExc.clear();
        m_traceAmp.clear();
        m_genTime = m_genLast = 0.0;
    }
    if (m_genRpm <= 0.f) m_genRpm = static_cast<float>(rated);
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##grpm", &m_genRpm, 0.f, static_cast<float>(rated * 1.2), "obroty silnika %.0f obr/min");
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##gload", &m_genLoad, 0.f, 1.f, "obciążenie %.2f");
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##gspeed", &m_genSpeed, 0.f, 30.f, "prędkość pojazdu %.1f m/s");
    double dt = std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 0.1);
    m_genAngle = std::fmod(m_genAngle + static_cast<float>(m_genRpm) / 60.f * 6.2831853f * static_cast<float>(dt) / m_slow, 6.2831853f);
    ImGui::SetNextItemWidth(width);
    ImGui::SliderFloat("##gslow", &m_slow, 1.f, 200.f, "zwolnienie wirnika x%.0f", ImGuiSliderFlags_Logarithmic);
    const double target = m_genOn ? 1.0 : 0.0;
    const double tau = target > m_genExc ? up : down;
    m_genExc = tau > 0.0 ? m_genExc + (target - m_genExc) * (1.0 - std::exp(-dt / tau)) : target;
    m_genTime += dt;
    const double rpmFrac = m_genRpm / rated;
    const double volts = uNom * m_genExc * rpmFrac;
    const double amps = iNom * m_genLoad * m_genExc;
    const double kw = volts * amps / 1000.0;
    const double cap = pNom > 0.0 ? pNom : uNom * iNom / 1000.0;
    const double force = m_genSpeed <= vhyp ? 1.0 : vhyp / m_genSpeed;
    playGeneratorSound(m_genRpm, rated, m_genExc * (0.15 + 0.85 * m_genLoad));
    if (m_genTime - m_genLast > 0.1 || m_genTime < m_genLast) {
        m_genLast = m_genTime;
        m_traceExc.push_back(static_cast<float>(m_genExc));
        m_traceAmp.push_back(static_cast<float>(amps));
        if (m_traceExc.size() > 240) {
            m_traceExc.erase(m_traceExc.begin());
            m_traceAmp.erase(m_traceAmp.begin());
        }
    }
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float radius = std::min(width / 4.f - 6.f, 52.f);
    const float cy = o.y + radius + 8.f;
    drawDial(o.x + width * 0.125f, cy, radius, static_cast<float>(m_genExc), 1.01f, "wzbudzenie", std::format("{:.0f} %", m_genExc * 100.0).c_str());
    drawDial(o.x + width * 0.375f, cy, radius, uNom > 0.0 ? static_cast<float>(volts / uNom) : 0.f, 1.05f, "napięcie V", std::format("{:.0f}", volts).c_str());
    drawDial(o.x + width * 0.625f, cy, radius, iNom > 0.0 ? static_cast<float>(amps / iNom) : 0.f, 1.01f, "prąd A", std::format("{:.0f}", amps).c_str());
    drawDial(o.x + width * 0.875f, cy, radius, cap > 0.0 ? static_cast<float>(kw / cap) : 0.f, 1.0f, "moc kW", std::format("{:.0f}", kw).c_str());
    ImGui::Dummy({width, radius * 2.f + 40.f});
    if (cap > 0.0 && kw > cap) ImGui::TextColored({1.f, 0.4f, 0.35f, 1.f}, "Przeciążenie: %.0f kW > %.0f kW ciągłych", kw, cap);
    ImGui::Text("Siła trakcyjna przy tej prędkości: %.0f %% (hiperbola od %.1f m/s)", force * 100.0, vhyp);
    // Rotor with poles, turning with the engine rpm (slowed down).
    const ImVec2 r0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c{r0.x + width * 0.5f, r0.y + 60.f};
    dl->AddCircle(c, 54.f, IM_COL32(70, 100, 150, 255), 40, 3.f);
    for (int i = 0; i < 6; ++i) {
        const float a = m_genAngle + i * 1.0471976f;
        const ImU32 col = (i % 2) ? IM_COL32(200, 16, 46, 255) : IM_COL32(60, 110, 200, 255);
        const float glow = static_cast<float>(m_genExc);
        dl->AddQuadFilled({c.x + std::cos(a - 0.22f) * 22.f, c.y + std::sin(a - 0.22f) * 22.f}, {c.x + std::cos(a + 0.22f) * 22.f, c.y + std::sin(a + 0.22f) * 22.f},
                          {c.x + std::cos(a + 0.18f) * 46.f, c.y + std::sin(a + 0.18f) * 46.f}, {c.x + std::cos(a - 0.18f) * 46.f, c.y + std::sin(a - 0.18f) * 46.f},
                          glow > 0.05f ? col : IM_COL32(60, 70, 90, 255));
    }
    dl->AddCircleFilled(c, 10.f, IM_COL32(244, 244, 239, 255));
    ImGui::Dummy({width, 124.f});
    std::vector<std::pair<float, float>> exc, amp;
    for (std::size_t i = 0; i < m_traceExc.size(); ++i) {
        exc.emplace_back(static_cast<float>(i), m_traceExc[i] * 100.f);
        amp.emplace_back(static_cast<float>(i), iNom > 0.0 ? m_traceAmp[i] / static_cast<float>(iNom) * 100.f : 0.f);
    }
    drawPlot("Wzbudzenie i prąd w czasie [%]", width, 120.f, exc, amp, "czas", "wzbudzenie", "prąd");
}

void ComponentEditor::drawBench(float width) {
    rebuildBench();
    ui::heading("Stanowisko prób");
    if (!m_benchOk) {
        ImGui::TextWrapped("Napraw błędy w pliku, żeby uruchomić silnik na stanowisku.");
        return;
    }
    const float half = (width - 6.f) / 2.f;
    refreshPreviewSounds(ComponentKind::Engine);
    if (ui::tile(m_sound ? "Dźwięk generowany: włączony" : "Dźwięk generowany: wyłączony", width, 28.f, m_sound)) m_sound = !m_sound;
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
    playEngineSound(m_bench.rpm, m_bench.running, m_benchLoad);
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
    drawEngineView(width, m_bench.running || m_bench.cranking);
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
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##comp_charts", nullptr, kFlags)) {
        ui::display("Podgląd", 30.f, ui::kSignWhite);
        const float w = width - 40.f;
        if (m_lines.empty() || m_kind == ComponentKind::Gearbox) silence();
        if (m_lines.empty()) {
            ImGui::TextDisabled("Wybierz komponent.");
        } else if (m_kind == ComponentKind::Engine) {
            const double power = designPowerKw();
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
            rebuildBench();
            drawDesign(w);
            drawEngine3D(w, m_bench.rpm, m_benchOk && (m_bench.running || m_bench.cranking));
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
            drawPlot("Wzbudzenie: narastanie i opadanie", w, 110.f, rise, fall, "czas [s]", "narastanie", "opadanie");
            drawPlot("Siła w funkcji prędkości (względna)", w, 110.f, force, {}, "prędkość [m/s]", "prąd, potem moc", "");
            drawGeneratorBench(w);
        } else if (m_kind == ComponentKind::TractionMotor) {
            const double un = std::max(50.0, number("info.voltage_v", 600.0)), in = std::max(10.0, number("info.current_a", 300.0));
            const double nn = std::max(50.0, number("info.rated_rpm", 500.0)), nmax = std::max(nn, number("info.max_rpm", 2000.0));
            const double imax = std::max(in, number("info.start_current_a", 2.0 * in));
            const double tn = number("info.power_kw", 100.0) * 1000.0 / (nn * 2.0 * 3.14159265 / 60.0);
            std::vector<std::pair<float, float>> torque, current;
            for (int i = 0; i <= 60; ++i) {
                const double n = nn * 0.15 + (nmax - nn * 0.15) * i / 60.0;
                const double cur = std::min(imax, in * nn / n);
                current.emplace_back(static_cast<float>(n), static_cast<float>(cur));
                torque.emplace_back(static_cast<float>(n), static_cast<float>(tn * std::pow(cur / in, 1.6)));
            }
            (void)un;
            drawPlot("Moment w funkcji obrotów (stałe napięcie)", w, 110.f, torque, {}, "obr/min", "moment [Nm]", "");
            drawPlot("Prąd w funkcji obrotów", w, 110.f, current, {}, "obr/min", "prąd [A]", "");
            drawMotorBench(w);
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
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) close();
}

} // namespace game
