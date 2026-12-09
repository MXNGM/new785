#include "import_panel.hpp"

#include "te/core/types.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#endif

namespace game {

namespace fs = std::filesystem;

namespace {

std::string pickFile(bool dds) {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = dds ? L"Tekstura DDS (*.dds)\0*.dds\0" : L"Model E3D (*.e3d)\0*.e3d\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return fs::path(buffer).string();
#else
    (void)dds;
#endif
    return {};
}

std::string cleanName(std::string s) {
    for (char& c : s) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
    }
    return s;
}

// "6d-099" -> "099": the digits after the last '-' or '_' as a first guess of the number.
std::string guessNumber(const std::string& stem) {
    const auto at = stem.find_last_of("-_");
    const std::string tail = at == std::string::npos ? stem : stem.substr(at + 1);
    return std::all_of(tail.begin(), tail.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }) ? tail : std::string{};
}

void setText(char* dst, te::usize size, const std::string& s) {
    std::strncpy(dst, s.c_str(), size - 1);
    dst[size - 1] = 0;
}

} // namespace

void ImportPanel::fill(std::vector<Choice>& into, const std::vector<std::string>& names, bool numbers) {
    into.clear();
    for (const std::string& n : names) {
        Choice c;
        c.name = n;
        if (numbers) setText(c.number, sizeof(c.number), guessNumber(n));
        into.push_back(std::move(c));
    }
}

void ImportPanel::loadModelSources(const fs::path& e3d) {
    m_message.clear();
    std::error_code ec;
    if (!fs::is_regular_file(e3d, ec)) {
        m_message = "Nie ma takiego pliku.";
        return;
    }
    const te::assets::E3dSources src = te::assets::scanE3dSources(e3d);
    fill(m_skins, src.skins, true);
    fill(m_normals, src.normals, false);
    if (!m_skins.empty()) m_skins.front().selected = true;
}

void ImportPanel::loadSkinSources(const fs::path& anyDds) {
    m_skinSourceDir = anyDds.parent_path();
    fill(m_skins, te::assets::listDds(m_skinSourceDir), true);
}

void ImportPanel::draw() {
    if (!m_open) return;
    ImGui::SetNextWindowSize({600.f, 600.f}, ImGuiCond_Appearing);
    if (!ImGui::Begin("Importuj E3D", &m_open)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabBar("importTabs")) {
        if (ImGui::BeginTabItem("Nowy model")) {
            drawNewModel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Dodaj malowanie")) {
            drawAddSkins();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (!m_message.empty()) ImGui::TextWrapped("%s", m_message.c_str());
    ImGui::End();
}

void ImportPanel::drawNewModel() {
    ImGui::SetNextItemWidth(400.f);
    ImGui::InputText("##path", m_path, sizeof(m_path));
    ImGui::SameLine();
    if (ImGui::Button("Wybierz...")) {
        if (const std::string f = pickFile(false); !f.empty()) {
            setText(m_path, sizeof(m_path), f);
            if (m_name[0] == 0) setText(m_name, sizeof(m_name), cleanName(fs::path(f).stem().string()));
            loadModelSources(f);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Wczytaj")) loadModelSources(m_path);
    ImGui::SetNextItemWidth(220.f);
    ImGui::InputText("Nazwa lokomotywy (folder i .veh)", m_name, sizeof(m_name));
    ImGui::TextDisabled("Np. SM42: jeden model (6d, 6d1...), wiele malowan z numerami.");

    ImGui::Text("Malowania (skins): zaznacz i wpisz numer");
    ImGui::BeginChild("skins", {0.f, 190.f}, ImGuiChildFlags_Borders);
    for (Choice& c : m_skins) {
        ImGui::PushID(c.name.c_str());
        ImGui::Checkbox(c.name.c_str(), &c.selected);
        ImGui::SameLine(260.f);
        ImGui::SetNextItemWidth(120.f);
        ImGui::InputText("numer", c.number, sizeof(c.number));
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::Text("Mapy normalnych (normals)");
    ImGui::BeginChild("normals", {0.f, 130.f}, ImGuiChildFlags_Borders);
    for (Choice& c : m_normals) ImGui::Checkbox(c.name.c_str(), &c.selected);
    ImGui::EndChild();

    const std::string name = cleanName(m_name);
    ImGui::BeginDisabled(m_path[0] == 0 || name.empty());
    if (ImGui::Button("Importuj", {160.f, 30.f})) {
        te::assets::E3dImportOptions o;
        o.e3dFile = m_path;
        o.outDir = m_vehiclesDir / name / "model";
        for (const Choice& c : m_skins) {
            if (c.selected) o.skins.push_back({c.name, c.number});
        }
        for (const Choice& c : m_normals) {
            if (c.selected) o.normals.push_back(c.name);
        }
        auto r = te::assets::importE3d(o);
        if (r) {
            m_message = "Gotowe: " + r.value();
            std::error_code ec;
            if (!fs::exists(m_vehiclesDir / name / (name + ".veh"), ec)) {
                m_message += "\nBrak " + name + "/" + name + ".veh: model pojawi sie po dodaniu tego pliku.";
            }
            m_imported = true;
        } else {
            m_message = "Blad: " + r.error().message;
        }
    }
    ImGui::EndDisabled();
}

void ImportPanel::drawAddSkins() {
    if (ImGui::Button("Odswiez liste pojazdow") || m_existing.empty()) {
        m_existing.clear();
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(m_vehiclesDir, ec)) {
            if (e.is_directory() && fs::exists(e.path() / "model" / "model.785m", ec)) m_existing.push_back(e.path().filename().string());
        }
        std::sort(m_existing.begin(), m_existing.end());
        m_target = m_existing.empty() ? -1 : std::min(std::max(m_target, 0), static_cast<int>(m_existing.size()) - 1);
    }
    ImGui::SetNextItemWidth(260.f);
    if (ImGui::BeginCombo("Pojazd", m_target >= 0 ? m_existing[static_cast<te::usize>(m_target)].c_str() : "(brak modeli)")) {
        for (int i = 0; i < static_cast<int>(m_existing.size()); ++i) {
            if (ImGui::Selectable(m_existing[static_cast<te::usize>(i)].c_str(), i == m_target)) m_target = i;
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Wybierz plik DDS z folderu z malowaniami...")) {
        if (const std::string f = pickFile(true); !f.empty()) loadSkinSources(f);
    }
    if (!m_skinSourceDir.empty()) ImGui::TextDisabled("%s", m_skinSourceDir.string().c_str());
    ImGui::BeginChild("addskins", {0.f, 300.f}, ImGuiChildFlags_Borders);
    for (Choice& c : m_skins) {
        ImGui::PushID(c.name.c_str());
        ImGui::Checkbox(c.name.c_str(), &c.selected);
        ImGui::SameLine(260.f);
        ImGui::SetNextItemWidth(120.f);
        ImGui::InputText("numer", c.number, sizeof(c.number));
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::BeginDisabled(m_target < 0 || m_skinSourceDir.empty());
    if (ImGui::Button("Dodaj malowania", {160.f, 30.f})) {
        std::vector<te::assets::SkinEntry> chosen;
        for (const Choice& c : m_skins) {
            if (c.selected) chosen.push_back({c.name, c.number});
        }
        const fs::path modelDir = m_vehiclesDir / m_existing[static_cast<te::usize>(m_target)] / "model";
        auto r = te::assets::addSkins(modelDir, m_skinSourceDir, chosen);
        if (r) {
            m_message = "Dodano " + std::to_string(chosen.size()) + " malowan." + (r.value().empty() ? "" : "\nBlad: " + r.value());
            m_imported = true;
        } else {
            m_message = "Blad: " + r.error().message;
        }
    }
    ImGui::EndDisabled();
}

} // namespace game
