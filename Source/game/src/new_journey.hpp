#pragma once

#include "launcher.hpp"

#include "te/dyn/engine_def.hpp"
#include "te/dyn/vehicle_def.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenario_file.hpp"

#include <glm/vec2.hpp>

#include <map>
#include <string>
#include <vector>

namespace game {

enum class JourneyAction { None, Play, Back, Advanced };

// "Nowa jazda": pick a station, build the consist from any vehicles and click on the station map where it stands.
class NewJourney {
public:
    void setStations(std::vector<LauncherStation> stations);
    void setWorlds(std::vector<LauncherStation> worlds);
    void setComponents(const std::map<std::string, te::dyn::EngineDef>* generators, const std::map<std::string, te::dyn::EngineDef>* gearboxes,
                       const std::map<std::string, te::dyn::EngineDef>* tractionMotors = nullptr) {
        m_tractionMotors = tractionMotors;
        m_generators = generators;
        m_gearboxes = gearboxes;
    }
    void setEngines(const std::map<std::string, te::dyn::EngineDef>* engines) { m_engines = engines; }
    void setVehicles(const std::map<std::string, te::dyn::VehicleDef>* vehicles) { m_vehicles = vehicles; }
    void select(const std::string& stem);
    void refresh(std::vector<LauncherStation> stations, std::vector<LauncherStation> worlds);
    [[nodiscard]] JourneyAction draw();
    [[nodiscard]] const te::world::Scenario& scenario() const noexcept { return m_scenario; }
    [[nodiscard]] bool startInCab() const noexcept { return m_cab && !m_noPlayer; }
    void setVehicleSkins(const std::map<std::string, std::vector<te::assets::SkinEntry>>* skins) { m_skins = skins; }

private:
    struct StationInfo {
        bool loaded = false;
        std::string error;
        te::rail::TrackNetwork net;
        te::rail::TrackPosition start{};
        std::vector<std::vector<glm::dvec2>> lines;
        std::vector<te::world::PlatformPiece> platforms;
        glm::dvec2 lo{0.0}, hi{0.0};
        double gauge = 1.435;
        double trackKm = 0.0;
        double platformM = 0.0;
        int switches = 0;
        std::string exits;
        int tiles = 0;
    };
    struct Span {
        glm::dvec2 a, b;
        bool powered = false;
    };

    StationInfo& info(const std::string& key); // station stem, or "w:" + world stem
    [[nodiscard]] const std::vector<LauncherStation>& list() const { return m_mode == 1 ? m_worlds : m_stations; }
    void setMode(int mode);
    [[nodiscard]] StationInfo& current();
    [[nodiscard]] bool layout(const StationInfo& st, te::rail::TrackPosition front, std::vector<Span>* spans) const;
    bool autoPlace();
    void consistChanged();
    void fitView();
    [[nodiscard]] glm::vec2 toScreen(const glm::dvec2& p) const;
    [[nodiscard]] glm::dvec2 toWorld(const glm::vec2& p) const;
    [[nodiscard]] std::string vehicleLabel(const std::string& stem) const;
    [[nodiscard]] bool hasLoco() const;
    void drawStations(float width, float height);
    void drawMap(float x, float width, float height);
    void drawPanel(float x, float width, float height, JourneyAction& action);

    std::vector<LauncherStation> m_stations;
    std::vector<LauncherStation> m_worlds;
    int m_mode = 0; // 0 stations, 1 worlds
    std::map<std::string, StationInfo> m_info;
    const std::map<std::string, te::dyn::VehicleDef>* m_vehicles = nullptr;
    int m_station = 0;
    std::vector<std::string> m_consist;
    te::rail::TrackPosition m_front{};
    bool m_placed = false;
    bool m_cab = true;
    const std::map<std::string, te::dyn::EngineDef>* m_engines = nullptr;
    std::vector<std::string> m_engineOf;
    std::vector<std::string> m_airOf;
    std::vector<std::string> m_genOf;
    std::vector<std::string> m_gbxOf;
    std::vector<std::string> m_tmOf;
    const std::map<std::string, te::dyn::EngineDef>* m_generators = nullptr;
    const std::map<std::string, te::dyn::EngineDef>* m_gearboxes = nullptr;
    const std::map<std::string, te::dyn::EngineDef>* m_tractionMotors = nullptr;
    std::vector<std::string> m_skinOf;
    int m_sel = -1;
    int m_step = 0;
    int m_tab = 0;
    bool m_noPlayer = false;
    const std::map<std::string, std::vector<te::assets::SkinEntry>>* m_skins = nullptr;
    bool m_viewFitted = false;
    bool m_started = false;
    bool m_back = false;
    glm::dvec2 m_center{0.0};
    double m_scale = 1.0;
    glm::vec2 m_mapOrigin{0.f};
    glm::vec2 m_mapSize{1.f};
    te::world::Scenario m_scenario;
    std::string m_error;
};

} // namespace game
