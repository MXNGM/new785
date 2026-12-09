#pragma once

// "Importuj E3D" window of the launcher. Tab 1: import an E3D model (name of the vehicle, paintings with their
// numbers, normal maps) into assets/mods/vehicles/<name>/model/. Tab 2: add paintings to an existing vehicle.

#include "te/assets/e3d_import.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace game {

class ImportPanel {
public:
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
