#pragma once

// "Importuj E3D" window of the launcher. Tab 1: import an E3D model (name of the vehicle, paintings with their
// numbers, normal maps) into assets/mods/vehicles/<name>/model/. Tab 2: add paintings to an existing vehicle.

#include "te/assets/e3d_import.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <thread>
#include <vector>

namespace game {

// The vehicle's E3D for a picked .e3d / .mmd / .fiz ("models:" in the .mmd, else the same stem); empty = none.
[[nodiscard]] std::filesystem::path vehicleE3d(const std::filesystem::path& picked);
// <vehicleDir>/<name>.veh from the .fiz of the same stem, unless the .veh exists. Returns a line for the report.
std::string writeVehicleFromFiz(const std::filesystem::path& mmdOrE3d, const std::filesystem::path& vehicleDir);
// The MaSzyna vehicle folder of a picked file or folder; "" = none.
[[nodiscard]] std::filesystem::path vehicleFolder(const std::filesystem::path& picked);
// "st44_v2" -> "st44".
[[nodiscard]] std::string folderVehicleName(const std::filesystem::path& dir);
// Vehicle name of a folder group: `name`, or name_<member> for multiple units.
[[nodiscard]] std::string groupVehicleName(const std::vector<te::assets::VehicleGroup>& groups, const te::assets::VehicleGroup& g,
                                           const std::string& name);
// Each vehicle of the folder (all .mmd variants and paintings) into <vehiclesDir>/<vehicle>/model and its .veh. Returns the report.
std::string importFolder(const std::vector<te::assets::VehicleGroup>& groups, const std::filesystem::path& vehiclesDir,
                         const std::string& name, bool normals);
// "" = importable; else why not (EZT, electric loco, 6Dg). Checked for every import path.
[[nodiscard]] std::string incompatibility(const std::filesystem::path& dir, std::size_t groupCount);
// All paintings (numbers guessed from the names) and normal maps of the E3D.
[[nodiscard]] te::assets::E3dImportOptions autoImportOptions(const std::filesystem::path& e3d, const std::filesystem::path& vehicleDir);

class ImportPanel {
public:
    ImportPanel() = default;
    ImportPanel(const ImportPanel&) = delete;
    ImportPanel& operator=(const ImportPanel&) = delete;
    ~ImportPanel();
    void setVehiclesDir(std::filesystem::path dir) { m_vehiclesDir = std::move(dir); }
    void open() { m_open = true; }
    [[nodiscard]] bool isOpen() const noexcept { return m_open; }
    void draw();
    // True once after a successful import (the vehicle library must be reloaded).
    [[nodiscard]] bool takeImported() noexcept {
        const bool r = m_imported;
        m_imported = false;
        return r;
    }

private:
    struct Choice {
        std::string name;
        bool selected = false;
        char number[24] = {};
    };
    void loadModelSources(const std::filesystem::path& e3d);
    void loadSkinSources(const std::filesystem::path& anyDds);
    void drawNewModel();
    void drawAddSkins();
    static void fill(std::vector<Choice>& into, const std::vector<std::string>& names, bool numbers);
    void startPs2(const std::filesystem::path& e3d, const std::string& name, bool manual);
    void finishPs2();
    void startImportJob(std::string label, int total, std::function<std::string(std::atomic<int>&, bool&)> fn);
    void drawProgress() const;
    void runImport(const te::assets::E3dImportOptions& o, const std::string& name);
    [[nodiscard]] te::assets::E3dImportOptions manualOptions(const std::filesystem::path& e3d, const std::string& name, bool normals) const;
    void drawPs2Options();
    bool m_ps2Manual = false;

    void drawAuto();
    void scanFolder();
    std::vector<te::assets::VehicleGroup> m_variants;
    std::filesystem::path m_variantsDir;
    int m_tab = 0;
    struct LibraryEntry {
        std::filesystem::path dir;
        std::string name;
        std::string problem;
        std::vector<te::assets::VehicleGroup> groups;
        bool selected = false;
    };
    void drawLibrary();
    char m_root[512] = {};
    std::vector<LibraryEntry> m_library;
    std::future<std::vector<LibraryEntry>> m_libraryJob;
    char m_autoPath[512] = {};
    bool m_ps2 = false;
    int m_ps2Level = 1;
    int m_ps2Skin = 1;
    int m_ps2Tex = 1;
    std::thread m_worker;
    std::atomic<bool> m_workerDone{false};
    std::atomic<int> m_jobDone{0};
    int m_jobTotal = 0;
    int m_jobKind = 0;
    bool m_jobImported = false;
    std::string m_jobResult;
    std::string m_jobLabel;
    std::string m_jobSuffix;
    std::string m_variantsProblem;
    std::string m_modelProblem;
    int m_workerExit = 0;
    std::filesystem::path m_ps2Out;
    std::filesystem::path m_ps2E3d;
    std::string m_ps2Name;

    std::filesystem::path m_vehiclesDir;
    std::filesystem::path m_skinSourceDir;
    bool m_open = false;
    bool m_imported = false;
    char m_path[512] = {};
    char m_name[64] = {};
    int m_target = -1;
    std::vector<std::string> m_existing;
    std::vector<Choice> m_skins;
    std::vector<Choice> m_normals;
    std::string m_message;
};

} // namespace game
