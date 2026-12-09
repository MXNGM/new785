#pragma once

// "Importuj E3D" window of the launcher. Tab 1: import an E3D model (name of the vehicle, paintings with their
// numbers, normal maps) into assets/mods/vehicles/<name>/model/. Tab 2: add paintings to an existing vehicle.

#include "te/assets/e3d_import.hpp"

#include <atomic>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace game {

class ImportPanel {
public:
    ImportPanel() = default;
    ImportPanel(const ImportPanel&) = delete;
    ImportPanel& operator=(const ImportPanel&) = delete;
    ~ImportPanel();
    void setVehiclesDir(std::filesystem::path dir) { m_vehiclesDir = std::move(dir); }
    void open() { m_open = true; }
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
    void startPs2(const std::string& name);
    void finishPs2();
    void runImport(const std::filesystem::path& e3d, const std::string& name, bool normals);

    bool m_ps2 = false;
    int m_ps2Level = 1;
    int m_ps2Skin = 1;
    int m_ps2Tex = 1;
    std::thread m_worker;
    std::atomic<bool> m_workerDone{false};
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
