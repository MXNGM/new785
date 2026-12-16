#pragma once

// Temporary launcher (M4.5): pick a station, build consists from the vehicle library, place them
// on the station's tracks on an overview map, then "Graj". Replaced by the main menu in M6.

#include "import_panel.hpp"

#include "te/assets/model785.hpp"
#include "te/dyn/engine_def.hpp"
#include "te/dyn/vehicle_def.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/scenario_file.hpp"

#include <glm/vec2.hpp>

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace game {

struct LauncherStation {
    std::string stem;
    std::string name;
    std::filesystem::path file;
};

class Launcher {
public:
    void setStations(std::vector<LauncherStation> stations);
    void setVehicles(const std::map<std::string, te::dyn::VehicleDef>* vehicles) { m_vehicles = vehicles; }
    void setComponents(const std::map<std::string, te::dyn::EngineDef>* generators, const std::map<std::string, te::dyn::EngineDef>* gearboxes,
                       const std::map<std::string, te::dyn::EngineDef>* tractionMotors = nullptr) {
        m_tractionMotors = tractionMotors;
        m_generators = generators;
        m_gearboxes = gearboxes;
    }
    void setEngines(const std::map<std::string, te::dyn::EngineDef>* engines) { m_engines = engines; }
    void setVehicleSkins(const std::map<std::string, std::vector<te::assets::SkinEntry>>* skins) { m_skins = skins; }
    void setScenario(te::world::Scenario scenario);
    // Folder of named configurations (<name>.scn: map, consists, placement), saved and loaded by the player.
    void setConfigDir(std::filesystem::path dir);
    [[nodiscard]] const te::world::Scenario& scenario() const noexcept { return m_scenario; }

    // Draws the launcher over the whole window; true when "Graj" was pressed with a valid setup.
    [[nodiscard]] bool draw(float width, float height);
    // Exit requested from the launcher.
    [[nodiscard]] bool quitRequested() const noexcept { return m_quit; }
    // "Edytor" / "Generator" buttons: 0 none, 1 editor, 2 generator (read once, then cleared).
    [[nodiscard]] int takeToolRequest() noexcept { const int r = m_tool; m_tool = 0; return r; }
    [[nodiscard]] bool takeDepotRequest() noexcept { const bool r = m_depot; m_depot = false; return r; }

private:
    int m_tool = 0;
    bool m_depot = false;
    ImportPanel m_import;

public:
    void setVehiclesDir(std::filesystem::path dir) { m_import.setVehiclesDir(std::move(dir)); }
    // True once after an E3D import (reload the vehicle library).
    [[nodiscard]] bool takeVehiclesChanged() noexcept { return m_import.takeImported(); }
    void setMessage(std::string message) { m_message = std::move(message); }

private:
    struct VehicleSpan {
        glm::dvec2 a, b;
        bool powered = false;
    };
    struct PlacedView {
        std::vector<VehicleSpan> vehicles;
        std::vector<std::pair<te::rail::SegmentId, glm::dvec2>> intervals; // segment, [from, to] in s
        std::string error;
    };

    void selectStation(const std::string& stem);
    void rebuildPlaced();
    [[nodiscard]] PlacedView layout(const te::world::ScenarioConsist& c) const;
    [[nodiscard]] std::string validate(const te::world::ScenarioConsist& c, std::size_t ignore) const;
    [[nodiscard]] double gauge() const;
    void drawStationList();
    void drawLibrary();
    void drawConsistBuilder();
    void drawPlacedList();
    void drawMap();
    void drawConfigs();
    void refreshConfigs();
    [[nodiscard]] glm::vec2 toScreen(const glm::dvec2& p) const;
    [[nodiscard]] glm::dvec2 toWorld(const glm::vec2& p) const;

    std::vector<LauncherStation> m_stations;
    const std::map<std::string, te::dyn::VehicleDef>* m_vehicles = nullptr;
    te::world::Scenario m_scenario;
    te::rail::TrackNetwork m_track;
    bool m_trackLoaded = false;
    std::string m_loadError;
    std::vector<std::vector<glm::dvec2>> m_lines;
    std::vector<PlacedView> m_placed;

    std::vector<std::string> m_draft;
    std::vector<std::string> m_draftSkins; // parallel to m_draft, "" = default painting
    std::vector<std::string> m_draftEngines; // parallel to m_draft, "" = the original engine
    std::vector<std::string> m_draftGenerators;
    std::vector<std::string> m_draftGearboxes;
    std::vector<std::string> m_draftTractionMotors;
    const std::map<std::string, te::dyn::EngineDef>* m_generators = nullptr;
    const std::map<std::string, te::dyn::EngineDef>* m_gearboxes = nullptr;
    const std::map<std::string, te::dyn::EngineDef>* m_tractionMotors = nullptr;
    const std::map<std::string, te::dyn::EngineDef>* m_engines = nullptr;
    const std::map<std::string, std::vector<te::assets::SkinEntry>>* m_skins = nullptr;
    te::i8 m_draftDirection = 1;
    bool m_draftHandbrake = false;
    int m_selected = -1;
    std::string m_message;
    std::filesystem::path m_configDir;
    std::vector<std::string> m_configs; // stems, sorted
    std::array<char, 48> m_configName{};
    int m_configSelected = -1;
    bool m_quit = false;

    glm::dvec2 m_center{0.0};
    double m_scale = 1.0; // pixels per metre
    glm::vec2 m_mapOrigin{0.f};
    glm::vec2 m_mapSize{1.f};
    bool m_hoverValid = false;
    te::rail::TrackPosition m_hover{};
};

} // namespace game
