#include "import_panel.hpp"

#include "te/core/types.hpp"
#include "te/dyn/fiz_import.hpp"
#include "te/dyn/vehicle_io.hpp"

#include "ui_theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <format>
#include <fstream>
#include <future>
#include <iterator>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shobjidl.h>
#pragma comment(lib, "ole32.lib")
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
    ofn.hwndOwner = GetForegroundWindow();
    ofn.lpstrFilter = dds ? L"Tekstura DDS (*.dds)\0*.dds\0" : L"Pojazd MaSzyny (*.mmd;*.fiz;*.e3d)\0*.mmd;*.fiz;*.e3d\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return fs::path(buffer).string();
#else
    (void)dds;
#endif
    return {};
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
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

constexpr const char* kPs2Levels[] = {"lekka", "srednia", "mocna"};
constexpr const char* kPs2Ext[] = {"0.3,0.035", "0.15,0.07", "0.1,0.1"};
constexpr const char* kPs2Cab[] = {"0.4,0.008", "0.25,0.015", "0.18,0.025"};
constexpr const char* kPs2Int[] = {"0.35,0.015", "0.2,0.03", "0.12,0.05"};
constexpr const char* kPs2Skin[] = {"256", "512", "1024"};
constexpr const char* kPs2Tex[] = {"64", "128", "256"};

int runHidden(const std::wstring& cmd) {
#ifdef _WIN32
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring line = cmd;
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
#else
    (void)cmd;
    return -1;
#endif
}

std::wstring quoted(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }

std::wstring widen(const std::string& s) { return fs::path(s).wstring(); }

} // namespace

fs::path vehicleE3d(const fs::path& picked) {
    std::error_code ec;
    const std::string ext = lower(picked.extension().string());
    if (ext == ".e3d") return picked;
    fs::path mmd = picked;
    mmd.replace_extension(".mmd");
    if (fs::path p = te::assets::mmdModelE3d(mmd); !p.empty()) return p;
    fs::path same = picked;
    same.replace_extension(".e3d");
    if (fs::is_regular_file(same, ec)) return same;
    return {};
}

fs::path vehicleFolder(const fs::path& picked) {
    std::error_code ec;
    if (fs::is_directory(picked, ec)) return picked;
    return picked.has_extension() ? picked.parent_path() : fs::path{};
}

std::string pickFolder() {
#ifdef _WIN32
    std::string out;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS);
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(GetForegroundWindow())) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                out = fs::path(path).string();
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return out;
#else
    return {};
#endif
}

std::string engineType(const fs::path& dir) {
    std::error_code ec;
    std::string found;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string ext = lower(e.path().extension().string());
        if (ext != ".fiz" && ext != ".inc") continue;
        std::ifstream in(e.path(), std::ios::binary);
        const std::string text = lower(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
        for (std::size_t at = text.find("enginetype="); at != std::string::npos; at = text.find("enginetype=", at + 11)) {
            std::size_t end = at + 11;
            while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end]))) ++end;
            found += text.substr(at + 11, end - at - 11) + ";";
        }
    }
    return found;
}

std::string incompatibility(const fs::path& dir, std::size_t groupCount) {
    if (groupCount > 1) return "EZT (zespół): niekompatybilne";
    const std::string engine = engineType(dir);
    if (engine.find("electric") != std::string::npos && engine.find("diesel") == std::string::npos) return "elektrowóz: niekompatybilne";
    if (lower(dir.filename().string()).find("6dg") != std::string::npos) return "6Dg: niekompatybilne (import się wywala)";
    return {};
}

std::string folderVehicleName(const fs::path& dir) {
    std::string n = lower(dir.filename().string());
    if (const auto v = n.rfind("_v"); v != std::string::npos && v + 2 < n.size() &&
                                       std::all_of(n.begin() + static_cast<std::ptrdiff_t>(v + 2), n.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
        n.resize(v);
    return cleanName(n);
}

std::string groupVehicleName(const std::vector<te::assets::VehicleGroup>& groups, const te::assets::VehicleGroup& g, const std::string& name) {
    return groups.size() == 1 && g.name.empty() ? name : cleanName(name + "_" + g.name);
}

std::string importFolder(const std::vector<te::assets::VehicleGroup>& groups, const fs::path& vehiclesDir, const std::string& name, bool normals) {
    if (groups.empty()) return "Błąd: brak .mmd z modelem w folderze";
    if (const std::string why = incompatibility(groups.front().variants.front().mmd.parent_path(), groups.size()); !why.empty()) return "Błąd: " + why;
    std::string out;
    int ok = 0;
    for (const te::assets::VehicleGroup& g : groups) {
        const std::string vname = groupVehicleName(groups, g, name);
        const fs::path vehicleDir = vehiclesDir / vname;
        auto r = te::assets::importVehicleFolder(g.variants, vehicleDir / "model", normals);
        if (!r) {
            out += "\n" + vname + ": blad: " + r.error().message;
            continue;
        }
        ++ok;
        out += "\n" + vname + ": " + r.value().substr(0, r.value().find('\n')) + "; " + writeVehicleFromFiz(g.variants.front().mmd, vehicleDir);
    }
    return (ok > 0 ? "Gotowe: " : "Błąd: ") + std::to_string(ok) + "/" + std::to_string(groups.size()) + " pojazdów" + out;
}

std::string writeVehicleFromFiz(const fs::path& mmdOrE3d, const fs::path& vehicleDir) {
    const std::string name = vehicleDir.filename().string();
    const fs::path veh = vehicleDir / (name + ".veh");
    std::error_code ec;
    if (fs::exists(veh, ec) && te::dyn::loadVehicleDef(veh)) return name + ".veh juz jest (bez zmian)";
    fs::path fiz = mmdOrE3d;
    fiz.replace_extension(".fiz");
    auto def = te::dyn::vehicleDefFromFiz(fiz);
    if (!def) return "Brak " + name + ".veh: " + def.error().message;
    def.value().name = name;
    const bool diesel = def.value().diesel.present;
    if (diesel) {
        def.value().diesel = te::dyn::DieselDef{};
        def.value().diesel.present = true;
        def.value().diesel.engineless = true;
    }
    fs::create_directories(vehicleDir, ec);
    if (auto r = te::dyn::saveVehicleDef(veh, def.value()); !r) return "Błąd zapisu .veh: " + r.error().message;
    return name + ".veh z " + fiz.filename().string() + (diesel ? " (bez silnika: wybierz silnik .785.eng, inaczej nie ruszy)" : "");
}

te::assets::E3dImportOptions autoImportOptions(const fs::path& e3d, const fs::path& vehicleDir) {
    te::assets::E3dImportOptions o;
    o.e3dFile = e3d;
    o.outDir = vehicleDir / "model";
    const te::assets::E3dSources src = te::assets::scanE3dSources(e3d);
    const std::string prefix = lower(e3d.stem().string()) + "-";
    for (const std::string& s : src.skins) o.skins.push_back({s, lower(s).starts_with(prefix) ? s.substr(prefix.size()) : s});
    o.normals = src.normals;
    return o;
}

ImportPanel::~ImportPanel() {
    if (m_worker.joinable()) m_worker.join();
}

void ImportPanel::runImport(const te::assets::E3dImportOptions& o, const std::string& name) {
    auto r = te::assets::importE3d(o);
    if (r) {
        m_message = "Gotowe: " + r.value() + "\n" + writeVehicleFromFiz(o.e3dFile, m_vehiclesDir / name);
        m_imported = true;
    } else {
        m_message = "Błąd: " + r.error().message;
    }
}

te::assets::E3dImportOptions ImportPanel::manualOptions(const fs::path& e3d, const std::string& name, bool normals) const {
    te::assets::E3dImportOptions o;
    o.e3dFile = e3d;
    o.outDir = m_vehiclesDir / name / "model";
    for (const Choice& c : m_skins) {
        if (c.selected) o.skins.push_back({c.name, c.number});
    }
    if (normals) {
        for (const Choice& c : m_normals) {
            if (c.selected) o.normals.push_back(c.name);
        }
    }
    return o;
}

void ImportPanel::startPs2(const fs::path& e3d, const std::string& name, bool manual) {
    fs::path script = m_vehiclesDir / ".." / ".." / ".." / "tools" / "ps2_vehicle" / "ps2_vehicle.py";
    std::error_code ec;
    if (!fs::is_regular_file(script, ec)) script = m_vehiclesDir / ".." / ".." / ".." / ".." / "Tools" / "ps2_vehicle" / "ps2_vehicle.py";
    if (!fs::is_regular_file(script, ec)) {
        m_message = "Błąd: nie ma " + fs::weakly_canonical(script, ec).string();
        return;
    }
    m_ps2E3d = e3d;
    m_ps2Manual = manual;
    m_ps2Name = name;
    m_ps2Out = fs::temp_directory_path(ec) / "785_ps2" / name;
    const std::wstring cmd = L"python -I " + quoted(fs::weakly_canonical(script, ec)) + L" " + quoted(m_ps2E3d) + L" " +
                             quoted(m_ps2Out) + L" --ext " + widen(kPs2Ext[m_ps2Level]) + L" --cab " + widen(kPs2Cab[m_ps2Level]) +
                             L" --int " + widen(kPs2Int[m_ps2Level]) + L" --skin-size " + widen(kPs2Skin[m_ps2Skin]) +
                             L" --tex-size " + widen(kPs2Tex[m_ps2Tex]);
    m_workerDone = false;
    m_jobKind = 0;
    m_jobTotal = 0;
    m_jobLabel = "Kompresja PS1";
    m_message.clear();
    m_worker = std::thread([this, cmd] {
        m_workerExit = runHidden(cmd);
        m_workerDone = true;
    });
}

void ImportPanel::startImportJob(std::string label, int total, std::function<std::string(std::atomic<int>&, bool&)> fn) {
    if (m_worker.joinable()) return;
    m_message.clear();
    m_jobKind = 1;
    m_jobLabel = std::move(label);
    m_jobTotal = total;
    m_jobDone = 0;
    m_jobImported = false;
    m_workerDone = false;
    m_worker = std::thread([this, fn = std::move(fn)] {
        bool imported = false;
        m_jobResult = fn(m_jobDone, imported);
        m_jobImported = imported;
        m_workerDone = true;
    });
}

void ImportPanel::drawProgress() const {
    if (!m_worker.joinable()) return;
    const float fraction = m_jobTotal > 0 ? static_cast<float>(m_jobDone.load()) / static_cast<float>(m_jobTotal) : -1.f * static_cast<float>(ImGui::GetTime());
    const std::string text = m_jobTotal > 0 ? std::format("{}: {}/{}", m_jobLabel, m_jobDone.load(), m_jobTotal) : m_jobLabel + "…";
    ImGui::ProgressBar(fraction, {-1.f, 22.f}, text.c_str());
}

void ImportPanel::finishPs2() {
    m_worker.join();
    if (m_jobKind == 1) {
        m_message = m_jobResult + m_jobSuffix;
        m_jobSuffix.clear();
        if (m_jobImported) m_imported = true;
        return;
    }
    if (m_workerExit != 0) {
        m_message = m_workerExit == -1 ? "Błąd: nie da się uruchomić Pythona"
                                       : "Błąd kompresji, kod " + std::to_string(m_workerExit) + " (python, numpy, Pillow?)";
        return;
    }
    const std::string report = "\nRaport: " + (m_ps2Out / "PS2_raport.txt").string();
    if (m_ps2Manual) {
        startImportJob("Import modelu", 0, [o = manualOptions(m_ps2Out / m_ps2E3d.filename(), m_ps2Name, false), name = m_ps2Name, dir = m_vehiclesDir](std::atomic<int>&, bool& imported) -> std::string {
            auto r = te::assets::importE3d(o);
            if (!r) return "Błąd: " + r.error().message;
            imported = true;
            return "Gotowe: " + r.value() + "\n" + writeVehicleFromFiz(o.e3dFile, dir / name);
        });
    } else {
        std::ifstream f(m_ps2Out / "folder.txt");
        std::string rel;
        std::getline(f, rel);
        auto groups = te::assets::scanVehicleFolder(m_ps2Out / rel);
        const int total = static_cast<int>(groups.size());
        startImportJob("Import pojazdu", total, [groups = std::move(groups), dir = m_vehiclesDir, name = m_ps2Name](std::atomic<int>& done, bool& imported) {
            std::string r = importFolder(groups, dir, name, false);
            imported = r.starts_with("Gotowe");
            done = static_cast<int>(groups.size());
            return r;
        });
    }
    m_jobSuffix = report;
}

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
    const fs::path dir = e3d.parent_path();
    m_modelProblem = incompatibility(dir, te::assets::scanVehicleFolder(dir).size());
    m_message = "Wczytano: " + std::to_string(m_skins.size()) + " malowań, " + std::to_string(m_normals.size()) + " map normalnych.";
}

void ImportPanel::loadSkinSources(const fs::path& anyDds) {
    m_skinSourceDir = anyDds.parent_path();
    fill(m_skins, te::assets::listDds(m_skinSourceDir), true);
}

void ImportPanel::draw() {
    if (m_worker.joinable() && m_workerDone) finishPs2();
    if (!m_open) return;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled({0.f, 0.f}, screen, IM_COL32(0, 0, 0, 120));
    const ImVec2 size{std::min(820.f, screen.x - 40.f), std::min(760.f, screen.y - 40.f)};
    ImGui::SetNextWindowPos({screen.x * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize(size);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##import", nullptr, kFlags)) {
        ui::display("Import pojazdu", 40.f, ui::kSignWhite);
        ImGui::Dummy({0.f, 6.f});
        const char* tabs[] = {"MaSzyna", "Cały folder", "Jeden model", "Malowania"};
        for (int i = 0; i < 4; ++i) {
            if (i) ImGui::SameLine(0.f, 8.f);
            if (ui::tile(tabs[i], 180.f, 40.f, m_tab == i)) m_tab = i;
        }
        ImGui::Dummy({0.f, 10.f});
        ImGui::BeginChild("##body", {0.f, -64.f}, ImGuiChildFlags_None);
        if (m_tab == 0) drawLibrary();
        else if (m_tab == 1) drawAuto();
        else if (m_tab == 2) drawNewModel();
        else drawAddSkins();
        if (!m_message.empty()) {
            ImGui::Dummy({0.f, 8.f});
            ImGui::TextWrapped("%s", m_message.c_str());
        }
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::Dummy({0.f, 2.f});
        ImGui::PushFont(ui::displayFont(), 21.f);
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 28.f - 160.f);
        if (ImGui::Button("Zamknij", {160.f, 38.f}) || (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !m_worker.joinable())) m_open = false;
        ImGui::PopFont();
    }
    ImGui::End();
}

void ImportPanel::drawLibrary() {
    ui::heading("Folder MaSzyny");
    ImGui::SetNextItemWidth(400.f);
    ImGui::InputText("##root", m_root, sizeof(m_root));
    ImGui::SameLine();
    const bool scanning = m_libraryJob.valid();
    ImGui::BeginDisabled(scanning);
    bool scan = false;
    if (ImGui::Button("Wybierz…##root")) {
        if (const std::string f = pickFolder(); !f.empty()) {
            setText(m_root, sizeof(m_root), f);
            scan = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Szukaj")) scan = true;
    ImGui::EndDisabled();
    if (scan && m_root[0]) {
        m_library.clear();
        m_libraryJob = std::async(std::launch::async, [root = fs::path(m_root)] {
            std::vector<LibraryEntry> out;
            std::error_code ec;
            std::vector<fs::path> dirs;
            for (const auto& e : fs::directory_iterator(root / "dynamic" / "pkp", ec)) {
                if (!e.is_directory()) continue;
                dirs.push_back(e.path());
                std::error_code ec2;
                for (const auto& sub : fs::directory_iterator(e.path(), ec2))
                    if (sub.is_directory()) dirs.push_back(sub.path());
            }
            for (const fs::path& d : dirs) {
                LibraryEntry le;
                le.dir = d;
                le.groups = te::assets::scanVehicleFolder(d);
                if (le.groups.empty()) continue;
                le.name = folderVehicleName(d);
                le.problem = incompatibility(d, le.groups.size());
                out.push_back(std::move(le));
            }
            std::sort(out.begin(), out.end(), [](const LibraryEntry& a, const LibraryEntry& b) { return a.name < b.name; });
            return out;
        });
    }
    if (m_libraryJob.valid()) {
        if (m_libraryJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) m_library = m_libraryJob.get();
        else ImGui::ProgressBar(-1.f * static_cast<float>(ImGui::GetTime()), {-1.f, 22.f}, "Szukanie pojazdów…");
    }
    if (m_library.empty()) return;
    ImGui::BeginChild("library", {0.f, 330.f}, ImGuiChildFlags_Borders);
    for (LibraryEntry& le : m_library) {
        ImGui::PushID(le.dir.string().c_str());
        if (le.problem.empty()) {
            ImGui::Checkbox(le.name.c_str(), &le.selected);
        } else {
            le.selected = false;
            ImGui::TextColored({1.f, 0.35f, 0.3f, 1.f}, "%s  (%s)", le.name.c_str(), le.problem.c_str());
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    const auto count = std::count_if(m_library.begin(), m_library.end(), [](const LibraryEntry& le) { return le.selected; });
    ImGui::BeginDisabled(count == 0 || m_worker.joinable());
    if (ImGui::Button(std::format("Importuj zaznaczone ({})", count).c_str(), {260.f, 30.f})) {
        std::vector<std::pair<std::string, std::vector<te::assets::VehicleGroup>>> jobs;
        for (const LibraryEntry& le : m_library) {
            if (le.selected && le.problem.empty()) jobs.emplace_back(le.name, le.groups);
        }
        startImportJob("Import pojazdów", static_cast<int>(jobs.size()),
                       [jobs = std::move(jobs), dir = m_vehiclesDir](std::atomic<int>& done, bool& imported) {
                           std::string report;
                           for (const auto& [name, groups] : jobs) {
                               const std::string r = importFolder(groups, dir, cleanName(name), true);
                               imported = imported || r.starts_with("Gotowe");
                               report += name + ": " + r + "\n";
                               ++done;
                           }
                           return report;
                       });
    }
    ImGui::EndDisabled();
    drawProgress();
}

void ImportPanel::drawPs2Options() {
    ImGui::Checkbox("Styl PS1 (mniej trójkątów, małe tekstury)", &m_ps2);
    if (m_ps2) {
        ImGui::SetNextItemWidth(120.f);
        ImGui::Combo("Model", &m_ps2Level, kPs2Levels, 3);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.f);
        ImGui::Combo("Malowanie", &m_ps2Skin, kPs2Skin, 3);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.f);
        ImGui::Combo("Tekstury", &m_ps2Tex, kPs2Tex, 3);
    }
}

void ImportPanel::scanFolder() {
    const fs::path dir = vehicleFolder(m_autoPath);
    m_variantsDir = dir;
    m_variants = dir.empty() ? std::vector<te::assets::VehicleGroup>{} : te::assets::scanVehicleFolder(dir);
    m_variantsProblem = m_variants.empty() ? std::string{} : incompatibility(dir, m_variants.size());
}

void ImportPanel::drawAuto() {
    ui::heading("Folder pojazdu");
    ImGui::SetNextItemWidth(400.f);
    if (ImGui::InputText("##autopath", m_autoPath, sizeof(m_autoPath))) {
        scanFolder();
        if (!m_variantsDir.empty()) setText(m_name, sizeof(m_name), folderVehicleName(m_variantsDir));
    }
    ImGui::SameLine();
    if (ImGui::Button("Wybierz…##auto")) {
        if (const std::string f = pickFile(false); !f.empty()) {
            setText(m_autoPath, sizeof(m_autoPath), fs::path(f).parent_path().string());
            scanFolder();
            setText(m_name, sizeof(m_name), folderVehicleName(m_variantsDir));
        }
    }
    ImGui::SetNextItemWidth(220.f);
    ImGui::InputText("Nazwa", m_name, sizeof(m_name));
    if (m_autoPath[0]) {
        if (m_variants.empty()) {
            ImGui::TextColored({1.f, 0.5f, 0.4f, 1.f}, "Brak pojazdu (.mmd z modelem) w %s", m_variantsDir.string().c_str());
        } else {
            if (!m_variantsProblem.empty()) ImGui::TextColored({1.f, 0.35f, 0.3f, 1.f}, "Nie można zaimportować: %s", m_variantsProblem.c_str());
            ImGui::BeginChild("variants", {0.f, 180.f}, ImGuiChildFlags_Borders);
            for (const te::assets::VehicleGroup& g : m_variants) {
                if (m_variants.size() > 1) ImGui::TextColored({0.6f, 0.85f, 1.f, 1.f}, "%s", groupVehicleName(m_variants, g, cleanName(m_name)).c_str());
                for (te::usize i = 0; i < g.variants.size(); ++i) {
                    const auto& v = g.variants[i];
                    ImGui::Text("  %s%s  %s  (malowania: %d)", v.name.c_str(), i == 0 ? " [domyślny]" : "", v.e3d.filename().string().c_str(),
                                static_cast<int>(v.skins.size()));
                }
            }
            ImGui::EndChild();
        }
    }
    drawPs2Options();
    const std::string name = cleanName(m_name);
    ImGui::BeginDisabled(m_variants.empty() || name.empty() || m_worker.joinable() || !m_variantsProblem.empty());
    if (ImGui::Button(m_worker.joinable() ? "Pracuję…" : "Importuj", {160.f, 30.f})) {
        m_variantsProblem = incompatibility(m_variantsDir, m_variants.size());
        if (!m_variantsProblem.empty()) {
            m_message = "Błąd: " + m_variantsProblem;
        } else if (m_ps2) {
            startPs2(m_variantsDir, name, false);
        } else {
            startImportJob("Import pojazdu", static_cast<int>(m_variants.size()),
                           [groups = m_variants, dir = m_vehiclesDir, name](std::atomic<int>& done, bool& imported) {
                               std::string r = importFolder(groups, dir, name, true);
                               imported = r.starts_with("Gotowe");
                               done = static_cast<int>(groups.size());
                               return r;
                           });
        }
    }
    ImGui::EndDisabled();
    drawProgress();
}

void ImportPanel::drawNewModel() {
    ui::heading("Model E3D");
    ImGui::SetNextItemWidth(400.f);
    ImGui::InputText("##path", m_path, sizeof(m_path));
    ImGui::SameLine();
    if (ImGui::Button("Wybierz…")) {
        if (const std::string picked = pickFile(false); !picked.empty()) {
            const fs::path e = vehicleE3d(picked);
            const std::string f = e.empty() ? picked : e.string();
            setText(m_path, sizeof(m_path), f);
            if (m_name[0] == 0) setText(m_name, sizeof(m_name), cleanName(fs::path(f).stem().string()));
            loadModelSources(f);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Wczytaj")) {
        const fs::path e = vehicleE3d(m_path);
        if (!e.empty()) setText(m_path, sizeof(m_path), e.string());
        loadModelSources(e.empty() ? fs::path(m_path) : e);
    }
    ImGui::SetNextItemWidth(220.f);
    ImGui::InputText("Nazwa", m_name, sizeof(m_name));

    ui::heading("Malowania");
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
    ui::heading("Mapy normalnych");
    ImGui::BeginChild("normals", {0.f, 130.f}, ImGuiChildFlags_Borders);
    for (Choice& c : m_normals) ImGui::Checkbox(c.name.c_str(), &c.selected);
    ImGui::EndChild();

    drawPs2Options();

    const std::string name = cleanName(m_name);
    if (!m_modelProblem.empty()) ImGui::TextColored({1.f, 0.35f, 0.3f, 1.f}, "Nie można zaimportować: %s", m_modelProblem.c_str());
    ImGui::BeginDisabled(m_path[0] == 0 || name.empty() || m_worker.joinable() || !m_modelProblem.empty());
    if (ImGui::Button(m_worker.joinable() ? "Pracuję…" : "Importuj", {160.f, 30.f})) {
        const fs::path dir = fs::path(m_path).parent_path();
        m_modelProblem = incompatibility(dir, te::assets::scanVehicleFolder(dir).size());
        if (!m_modelProblem.empty()) {
            m_message = "Błąd: " + m_modelProblem;
        } else if (m_ps2) {
            startPs2(m_path, name, true);
        } else {
            startImportJob("Import modelu", 0, [o = manualOptions(m_path, name, true), name, dir = m_vehiclesDir](std::atomic<int>&, bool& imported) -> std::string {
                auto r = te::assets::importE3d(o);
                if (!r) return "Błąd: " + r.error().message;
                imported = true;
                return "Gotowe: " + r.value() + "\n" + writeVehicleFromFiz(o.e3dFile, dir / name);
            });
        }
    }
    ImGui::EndDisabled();
    drawProgress();
}

void ImportPanel::drawAddSkins() {
    if (ImGui::Button("Odśwież listę") || m_existing.empty()) {
        m_existing.clear();
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(m_vehiclesDir, ec)) {
            if (e.is_directory() && fs::exists(e.path() / "model" / "model.785m", ec)) m_existing.push_back(e.path().filename().string());
        }
        std::sort(m_existing.begin(), m_existing.end());
        m_target = m_existing.empty() ? -1 : std::min(std::max(m_target, 0), static_cast<int>(m_existing.size()) - 1);
    }
    ImGui::SetNextItemWidth(260.f);
    if (ImGui::BeginCombo("Pojazd", m_target >= 0 ? m_existing[static_cast<te::usize>(m_target)].c_str() : "(brak pojazdów)")) {
        for (int i = 0; i < static_cast<int>(m_existing.size()); ++i) {
            if (ImGui::Selectable(m_existing[static_cast<te::usize>(i)].c_str(), i == m_target)) m_target = i;
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Wybierz plik DDS z malowaniami…")) {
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
            m_message = "Dodano " + std::to_string(chosen.size()) + " malowań." + (r.value().empty() ? "" : "\nBłąd: " + r.value());
            m_imported = true;
        } else {
            m_message = "Błąd: " + r.error().message;
        }
    }
    ImGui::EndDisabled();
}

} // namespace game
