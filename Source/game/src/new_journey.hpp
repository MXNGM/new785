#pragma once

#include "launcher.hpp"

#include "te/dyn/vehicle_def.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenario_file.hpp"

#include <glm/vec2.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace game {

enum class JourneyAction { None, Play, Back, Advanced };

// What the picker needs to show a station or a world: tracks and platforms as vectors plus a few numbers.
// Cached on disk (assets/cache/journey), so browsing never parses the stations again.
struct JourneyView {
    std::string error;
    std::vector<std::vector<glm::dvec2>> lines;
    std::vector<te::world::PlatformPiece> platforms;
    glm::dvec2 lo{0.0}, hi{0.0};
    double gauge = 1.435;
    double trackKm = 0.0;
    double platformM = 0.0;
    int switches = 0;
    int tiles = 0;
    std::string exits;
};
// The full network, loaded in the background only for the chosen station (placing the consist needs it).
struct JourneyFull : JourneyView {
    te::rail::TrackNetwork net;
    te::rail::TrackPosition start{};
};

class SilhouetteCache;
class JourneyLoader;

// "Nowa jazda": three steps (where / with what / how) in the style of the departures poster.
class NewJourney {
public:
    NewJourney();
    ~NewJourney();
    NewJourney(const NewJourney&) = delete;
    NewJourney& operator=(const NewJourney&) = delete;

    void setStations(std::vector<LauncherStation> stations);
    void setWorlds(std::vector<LauncherStation> worlds);
    void setVehicles(const std::map<std::string, te::dyn::VehicleDef>* vehicles) { m_vehicles = vehicles; }
    void setVehiclesDir(std::filesystem::path dir);
    void setCacheDir(std::filesystem::path dir);
    void select(const std::string& stem);
    void selectWorld(const std::string& stem) { setMode(1); select(stem); }
    void setStep(int step) { m_step = m_prevStep = std::clamp(step, 0, 2); m_progress = static_cast<float>(m_step + 1) / 3.f; }
    void refresh(std::vector<LauncherStation> stations, std::vector<LauncherStation> worlds);
    [[nodiscard]] JourneyAction draw();
    [[nodiscard]] const te::world::Scenario& scenario() const noexcept { return m_scenario; }
    [[nodiscard]] bool startInCab() const noexcept { return m_cab && !m_noPlayer; }
    void setVehicleSkins(const std::map<std::string, std::vector<te::assets::SkinEntry>>* skins) { m_skins = skins; }

private:
    struct Span {
        glm::dvec2 a, b;
        bool powered = false;
    };
    struct Car {
        std::string id;
        std::string skin;
    };
    struct Train {
        std::vector<Car> cars;
        te::rail::TrackPosition front{};
        bool placed = false;
    };

    [[nodiscard]] const std::vector<LauncherStation>& list() const { return m_mode == 1 ? m_worlds : m_stations; }
    [[nodiscard]] std::string key() const;
    [[nodiscard]] const JourneyView* view();
    [[nodiscard]] std::shared_ptr<const JourneyFull> full();
    [[nodiscard]] Train& cur() { return m_trains[static_cast<std::size_t>(m_active)]; }
    void setMode(int mode);
    void settle();
    [[nodiscard]] bool layoutCars(const JourneyFull& st, const std::vector<Car>& cars, te::rail::TrackPosition front, std::vector<Span>* spans) const;
    [[nodiscard]] bool conflicts(const JourneyFull& st, const std::vector<Span>& spans, int except) const;
    [[nodiscard]] bool placeable(const JourneyFull& st, const std::vector<Car>& cars, te::rail::TrackPosition front, int except, std::vector<Span>* spans) const;
    bool autoPlace(int index);
    void consistChanged();
    void fitView();
    void gotoStep(int step);
    [[nodiscard]] glm::vec2 toScreen(const glm::dvec2& p) const;
    [[nodiscard]] glm::dvec2 toWorld(const glm::vec2& p) const;
    [[nodiscard]] std::string vehicleLabel(const std::string& stem) const;
    [[nodiscard]] bool hasLoco(const std::vector<Car>& cars) const;
    [[nodiscard]] std::string problem();
    void addCar(const std::string& id);
    void startScenario();
    void resetTrains();
    float drawTrainTabs(float x, float y, float maxWidth);

    void drawHeader(float w);
    void drawFooter(float w, float h, JourneyAction& action);
    void drawStepWhere(float x, float y, float w, float h);
    void drawStepWith(float x, float y, float w, float h);
    void drawStepHow(float x, float y, float w, float h);
    void drawMap(float x, float y, float w, float h, bool interactive);

    std::vector<LauncherStation> m_stations;
    std::vector<LauncherStation> m_worlds;
    int m_mode = 0; // 0 stations, 1 worlds
    const std::map<std::string, te::dyn::VehicleDef>* m_vehicles = nullptr;
    int m_station = 0;
    std::vector<Train> m_trains;
    int m_active = 0;
    bool m_needSetup = true;
    bool m_needPlace = true;
    bool m_cab = true;
    bool m_noPlayer = false;
    const std::map<std::string, std::vector<te::assets::SkinEntry>>* m_skins = nullptr;
    bool m_viewFitted = false;
    bool m_started = false;
    glm::dvec2 m_center{0.0};
    double m_scale = 1.0;
    glm::vec2 m_mapOrigin{0.f};
    glm::vec2 m_mapSize{1.f};
    te::world::Scenario m_scenario;
    std::string m_error;

    int m_step = 0;
    int m_prevStep = 0;
    double m_enter = 0.0;
    float m_progress = 0.f;
    float m_s = 1.f;
    float m_alpha = 1.f;
    char m_search[64]{};
    int m_filter = 0; // 0 all, 1 locomotives, 2 wagons
    int m_skinCar = -1;
    bool m_openSkin = false;
    bool m_flipRequest = false;
    bool m_scrollToSel = true;
    std::unique_ptr<SilhouetteCache> m_sil;
    std::unique_ptr<JourneyLoader> m_loader;
};

} // namespace game
