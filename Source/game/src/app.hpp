#pragma once

#include "sky.hpp"
#include "commands.hpp"
#include "demo_sim.hpp"
#include "generator_panel.hpp"
#include "launcher.hpp"
#include "main_menu.hpp"
#include "new_journey.hpp"
#include "world_creator.hpp"
#include "ambient_sound.hpp"
#include "loco_sound.hpp"
#include "platform_visuals.hpp"
#include "prop_visuals.hpp"
#include "scenery_visuals.hpp"
#include "track_editor.hpp"
#include "track_visuals.hpp"
#include "vegetation.hpp"
#include "map_loader.hpp"
#include "world_stream.hpp"

#include "te/assets/model785.hpp"
#include "te/world/world_file.hpp"
#include "te/core/clock.hpp"
#include "te/debugui/debug_ui.hpp"
#include "te/platform/action_map.hpp"
#include "te/platform/window.hpp"
#include "te/render/renderer.hpp"
#include "te/rhi/device.hpp"

#include <array>
#include <atomic>
#include <filesystem>
#include <future>
#include <map>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace game {

struct LaunchOptions {
    std::string screenshotPath;
    std::string sky = "sky_day_cumulus"; // assets/pack/*/sky/sky.txt name, "none" = gradient
    float skyTurn = -80.f;               // degrees, turns the sky and the sun (default: start view lit from behind)
    int screenshotFrame = 60;
    int windowWidth = 0, windowHeight = 0; // --window WxH (0 = default)
    std::string recordDir;     // --record <dir> <seconds>: every frame to <dir>/f_00000.png at 30 fps (fixed step)
    double recordSeconds = 0.0;
    double recordDelay = 3.0;  // --record-delay <s>: game time before the first saved frame
    std::string cameraPath;
    std::string driveScript;   // --drive <file>: "t notch N" / "t brake POS SERVICE%" / "t horn TONES" / "t independent PCT"    // --camera-path <file>: lines "t x y z yaw pitch" [s, m, rad]; camera follows them
    std::string cameraPreset = "origin";
    bool vsync = true;
    int throttle = 0; // initial notch (tests/screenshots)
    bool cabPanel = false; // open the F3 panel at start (screenshots)
    bool dashboard = false; // open the F2 gauges at start
    bool noDebug = false;   // hide the F1 debug panel at start
    bool mute = false;      // no audio device
    int lights = 0;   // initial headlamp mode 0..2 (tests/screenshots)
    std::string mapPath; // empty = assets/maps/test.785t if present, else the demo track
    bool editor = false; // start in editor mode
    bool exportVehicles = false; // write the built-in vehicles to assets/mods/vehicles and exit
    std::string loco;            // narrow-gauge player loco: lxd2 (default) | wls150
    bool autostart = false; // diesel loco engine running at once
    bool hideUi = false; // start with the debug panel hidden (screenshots)
    bool ps1 = false;    // hard PS1 effects on (480 lines, vertex snap, unfiltered textures)
    std::string station; // load mods/stations/<name>.stn (or the first stem starting with it)
    std::string switchStation; // test: load this station from inside the first UI frames (as a click in the editor would)
    std::string world;   // load mods/worlds/<name>.wld
    bool launcher = false; // force the old launcher (debug: lists of stations, consists, configs)
    bool menu = false;     // force the main menu (default when no --station/--map/--editor/--screenshot)
    bool newJourney = false;
    int journeyStep = 0;
    std::string journeyWorld;
    bool editorApp = false; // 785editor: station editor with the OSM generator, no launcher
    bool openWorldCreator = false; // 785editor: open the world creator at start
    bool openGenerator = false; // 785editor: open the "New station from OSM" window at start
    std::string scenarioPath;   // start from a .scn file (as the launcher's "Graj")
    bool depot = false;         // Lokomotywownia: vehicle viewer on a straight track
    std::string depotVehicle;   // "<veh>[@<painting>]" shown first
};

[[nodiscard]] LaunchOptions parseLaunchOptions(int argc, char** argv);

class App {
public:
    explicit App(LaunchOptions options) : m_options(std::move(options)) {}
    // Returns process exit code.
    int run();

private:
    bool init();
    void setCameraPreset(const std::string& name);
    void saveScreenshot(te::u32 width, te::u32 height);
    void buildTestScene();
    void handleInput();
    void toggleSwitch(te::rail::NodeId node);
    void handleEditorInput();
    void setEditorActive(bool active);
    bool loadMap(const std::filesystem::path& path);
    void drawDieselPanel(const te::dyn::Train& train);
    void saveMap(const std::filesystem::path& path);
    void drawEditorPanel();
    void drawEditorFiles();
    void drawEditorToolbar();
    void drawToolPanel();
    void drawToolOptions();
    void buildStation(const std::string& name);
    [[nodiscard]] bool fullScreenTool() const { return m_generator.isOpen() || m_worldCreator.isOpen(); }
    void scanWorlds();
    bool buildWorld(const std::string& stem);
    void leaveWorld();
    void saveGame();
    mutable std::vector<std::pair<std::filesystem::path, std::string>> m_saveList;
    mutable double m_saveListAt = -1.0;
    [[nodiscard]] std::vector<std::pair<std::filesystem::path, std::string>> listSaves() const;
    void refreshWorldScenery(const glm::dvec3& at, bool force);
    void saveStation();
    void applyTerrain(const te::world::Terrain& terrain);
    void showLoadingScreen(const std::string& title);
    void drawStationPicker();
    bool m_stationPickerOpen = false;
    [[nodiscard]] bool insideUiFrame() const;
    std::function<void()> m_deferredLoad;
    void setScenery(te::world::Scenery scenery, std::vector<te::world::Connector> connectors);
    bool applyLoadedMap(LoadedMap& map);
    void finishScenario(const te::world::Scenario& scenario);
    void stopStreaming();
    void materializeStreamed();
    void scanStations();
    void initLauncher();
    void enterEditorMode(int tool);
    void leaveEditorMode();
    bool m_toolOnly = false;
    bool m_editorEmbedded = false;
    void drawEditorWindow();
    void startFromLauncher();
    void startScenario(const te::world::Scenario& scenario);
    void startDepot();
    void returnToLauncher();
    void loadSettings();
    void saveSettings();
    double m_settingsSaveAt = 0.0; // > 0: write settings.txt at this time (after slider changes)
    void placeDepotVehicle(const std::string& vehicle, const std::string& skin);
    void drawDepotWindow();
    bool m_depot = false;
    std::string m_depotVehicle, m_depotSkin;
    Launcher m_launcher;
    bool m_launcherActive = false;
    // Player menus (T3.5): main menu over an orbiting station view, the old launcher behind "Wybierz".
    MainMenu m_menu;
    bool m_advancedLauncher = false;
    NewJourney m_journey;
    ImportPanel m_import;
    WorldCreator m_worldCreator;
    bool m_journeyOpen = false;
    bool m_pendingCab = false;
    bool m_pauseMenu = false;
    bool m_pausedBeforeMenu = false;
    int m_menuBackground = 0; // 0 load a station view on the next frame, 1 loading, 2 ready
    double m_orbitAngle = 0.0, m_orbitRadius = 300.0;
    glm::dvec3 m_orbitCenter{0.0};
    float m_volume = 1.f;
    float m_ambientVolume = 1.f;
    float m_trainVolume = 1.f;
    [[nodiscard]] SettingsState settingsState() const;
    void applySettingsState(const SettingsState& s);
    [[nodiscard]] MenuInfo menuInfo() const;
    void drawMenuScreen(double frameSeconds);
    void syncWorldVisuals();
    // Trailer capture (--record, --camera-path).
    struct CameraKey {
        double t = 0.0;
        glm::dvec3 pos{0.0};
        double yaw = 0.0, pitch = 0.0;
    };
    std::vector<CameraKey> m_cameraPath;
    std::vector<std::pair<double, Command>> m_driveScript; // sorted by time
    std::size_t m_driveNext = 0;
    double m_driveTime = 0.0;
    int m_recordFrame = 0; // frames rendered in record mode (the first kRecordWarmup are not saved)
    void applyCameraPath();
    void recordFrame(te::u32 width, te::u32 height);
    std::string m_toastEditError, m_toastMapMessage; // last texts turned into toasts
    void drawHud(); // driving strip at the bottom: speed, reverser, controller, PG/CH, valve, vigilance
    // Start requested from a menu: one frame shows the loading screen, the next one loads.
    std::optional<te::world::Scenario> m_pendingScenario;
    bool m_pendingDepot = false;
    int m_pendingFrames = 0;
    std::future<std::shared_ptr<LoadedMap>> m_loadJob;
    std::optional<te::world::Scenario> m_loadScenario;
    std::string m_loadTitle;
    std::atomic<float> m_loadProgress{0.f};
    bool m_waitChunks = false;
    double m_waitStarted = 0.0;
    glm::dvec3 m_streamFocus{0.0};
    SceneryStreamer m_streamer;
    static constexpr std::size_t kMaxSmokePuffs = 600;
    static constexpr double kSmokeRate = 0.35;
    static constexpr double kCabSmokeClear = 9.0;
    float m_treeDistance = 1500.f;
    float m_treeDistanceApplied = 1500.f;
    double m_treeDistanceAt = 0.0;
    std::shared_ptr<te::world::Scenery> m_streamScenery;
    [[nodiscard]] std::string stationTitle(const std::string& stem) const;
    [[nodiscard]] std::string worldTitle(const std::string& stem) const;
    void setPauseMenu(bool open);
    using StationEntry = std::pair<std::string, std::string>; // file stem, display name
    std::vector<StationEntry> m_stations;
    std::vector<StationEntry> m_worlds; // world file stem, display name
    std::map<std::string, std::filesystem::path> m_worldFiles;
    std::string m_worldStem; // non-empty while a world is loaded
    std::vector<te::world::WorldTileData> m_worldTiles;
    std::vector<te::world::Connector> m_worldConnectors;
    std::vector<bool> m_worldActive;
    std::map<std::string, std::filesystem::path> m_stationFiles; // file stem -> path (found recursively)
    void loadVehicles();
    void loadTurnouts();
    void saveUserTurnout(const te::world::TurnoutPrefab& t);
    void setPlanView(bool on);
    void rebuildTrackLabels();
    struct TrackLabel {
        enum Kind : te::u8 { Number, Dimension, Fouling } kind = Number;
        glm::dvec3 a{0.0}, b{0.0};
        std::string text;
        std::string detail;
    };
    std::vector<TrackLabel> m_trackLabels; // rebuilt on track change
    std::vector<te::render::Instance> m_bufferStops;
    std::vector<te::world::TurnoutPrefab> m_turnouts;
    bool m_planView = false;
    double m_planHeight = 400.0; // visible height of the 2D plan view [m]
    bool m_showDimensions = false;
    bool m_showFouling = true;
    std::optional<glm::dvec3> m_cursorWorld;
    void drawRunningGear(const te::rail::TrackNetwork& track, const te::rail::TrackPosition& pos,
                         const glm::dvec3& center, const glm::dvec3& dir, const te::dyn::VehicleDef& d, float floor);
    [[nodiscard]] std::filesystem::path resolveMapPath(const std::string& path) const;
    void updateCamera(double frameSeconds);
    void submitScene(double alpha);
    void drawWorldLabels();
    void rebuildMinimap();
    void drawMinimap();
    void drawCabDashboard();
    void drawCabPanel();
    void drawDebugPanel();
    void updateStats(double frameSeconds, double tickMs, te::u32 ticks);

    LaunchOptions m_options;
    std::unique_ptr<te::platform::Window> m_window;
    std::unique_ptr<te::rhi::Device> m_device;
    std::unique_ptr<te::render::Renderer> m_renderer;
    std::vector<SkyEntry> m_skies;
    std::vector<te::rhi::TextureHandle> m_skyTextures;
    int m_sky = -1;
    void selectSky(int index);
    std::unique_ptr<te::audio::AudioEngine> m_audio;
    LocoSound m_locoSound;
    AmbientSound m_ambientSound;
    void updateSound();
    void handleCabMouse(te::TickIndex next);
    const te::render::VehicleModel* m_cabModel = nullptr; // driven loco as drawn last frame (cab picking)
    glm::dvec3 m_cabPosition{0.0};
    glm::quat m_cabRotation{1.f, 0.f, 0.f, 0.f};
    int m_cabHover = -1;  // part under the mouse in the cab view
    te::u8 m_cabHold = 0; // control held with the mouse (buttons)
    bool m_cabHornHigh = false; // right button held on the horn lever (high tone)
    std::map<te::u32, double> m_wheelTravel; // vehicle id -> metres rolled (wheel animation)
    double m_frameSeconds = 0.0;
    [[nodiscard]] double shownRpm(const te::dyn::TrainVehicle& veh) const;
    void cabControlValues(const te::dyn::TrainVehicle& veh, std::array<float, te::assets::kCtlCount>& out) const;
    void animateCabControls(te::u32 vehicle, std::array<float, te::assets::kCtlCount>& controls);
    std::array<float, te::assets::kCtlCount> m_cabShown{};
    te::u32 m_cabShownVehicle = ~0u;
    double m_haslerClock = 0.0;
    float m_haslerSpeed = 0.f;
    bool m_haslerTick = false;
    std::unique_ptr<te::debugui::DebugUi> m_ui;
    te::platform::ActionMap m_actions;

    te::FixedStepClock m_clock{60};
    CommandQueue m_commands;
    DemoSim m_sim;

    te::render::Camera m_camera;
    float m_cameraSpeed = 15.f;
    te::render::MeshHandle m_box;
    // Vehicle models by vehicle name: path of assets/mods/vehicles/<id>/model/model.785m, loaded on first use.
    std::map<std::string, std::filesystem::path> m_modelPaths;
    std::map<std::string, std::optional<te::render::VehicleModel>> m_vehicleModels;
    [[nodiscard]] const te::render::VehicleModel* vehicleModel(const std::string& vehicleName, const std::string& skin);
    std::map<std::string, std::vector<te::assets::SkinEntry>> m_vehicleSkins; // .veh stem -> paintings (launcher)
    std::map<std::string, std::filesystem::path> m_vehicleDirs;              // .veh stem -> its folder
    void reloadVehicles();
    std::string m_depotConfirm; // "veh" or "veh@painting" waiting for confirmation
    std::filesystem::path m_assetsDir;
    TrackVisuals m_trackVisuals;
    // Static scenery of the loaded station (not simulation state); connectors refer to its track ids.
    te::world::Scenery m_scenery;
    std::vector<te::world::Connector> m_connectors;
    SceneryVisuals m_sceneryVisuals;
    GrassField m_grassField;
    std::vector<te::world::Tree> m_grassTufts;
    glm::dvec2 m_grassCenter{1e18};
    bool m_grassDirty = false;
    std::future<std::vector<te::world::Tree>> m_grassJob; // grass query running on a worker thread
    static constexpr double kGrassRadius = 200.0; // grass around the camera; the renderer keeps only what is in view [m]
    static constexpr double kGrassRefresh = 20.0; // camera move that remakes it [m]
    te::u64 m_trackVersionSeen = 0;
    te::u64 m_platformVersionSeen = 0;
    te::u64 m_propVersionSeen = 0;
    te::u64 m_zoneVersionSeen = 0;
    te::u64 m_fenceVersionSeen = 0;
    te::u64 m_objectVersionSeen = 0;
    te::u64 m_paintVersionSeen = 0;
    bool m_editorDrag = false; // LMB pressed in the world (not on the UI), still held
    std::string m_connectorMessage;
    bool m_showDashboard = false; // F2 in play mode
    bool m_showCabPanel = false;  // F3 in play mode: clickable loco controls
    bool m_panelReleaser = false; // held by the F3 buttons (OR-ed with the keys)
    bool m_panelSand = false;
    bool m_panelHorn = false;
    bool m_panelHornHigh = false;
    std::vector<std::string> m_trackErrors;
    TrackEditor m_editor;
    GeneratorPanel m_generator; // 785editor only
    bool m_editorActive = false;
    std::array<char, 260> m_mapPathBuf{};
    std::string m_mapMessage;
    std::filesystem::path m_stationPath; // .stn of the loaded station (editor: Save station)
    std::string m_stationName;
    te::rail::TrackPosition m_stationStart{};
    bool m_followTrain = false;
    double m_followDistance = 18.0;
    bool m_cabCamera = false;
    bool m_cabAim = false;
    std::optional<glm::dvec3> m_cabEye;
    std::optional<float> m_cabHeading; // loco heading last frame (cab view follows its turns)
    bool m_showDebugPanel = false;
    bool m_debugPanelSaved = false; // F1 window state kept in settings.txt (off for a new player)
    bool m_bareMode = false; // F10: no ImGui windows (FPS check)
    int m_fpsLimit = 240;    // frame cap without vsync, 0 = none (F1 slider, settings.txt)
    int m_titleFrames = 0;
    double m_titleTime = 0.0;
    // Vehicle bodies of the current frame (for side labels).
    struct BodyPose {
        glm::dvec3 center;
        glm::dvec3 dir;
        const te::dyn::VehicleDef* def;
    };
    std::vector<BodyPose> m_bodies;
    struct SmokePuff {
        glm::dvec3 position{0.0};
        glm::dvec3 velocity{0.0};
        float age = 0.f, life = 3.f, size = 0.3f, spin = 0.f, shade = 0.5f, heavy = 0.f, alpha = 1.f, growth = 4.f;
        double floor = -1e9;
        glm::dvec3 drift{0.0}; // own horizontal turbulence direction
        glm::dvec3 deflect{0.0}; // extra velocity from obstacles, fades out
    };
    using SmokeSettings = game::SmokeSettings;
    SmokeSettings m_smokeSettings; // F1 "Dym" sliders
    struct SmokeBody {
        glm::dvec3 center{0.0};
        glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
        glm::vec3 min{0.f}, max{0.f}; // model bounds
        glm::dvec3 velocity{0.0};
        double radius = 0.0; // bounding sphere around center (broad phase)
    };
    std::vector<SmokeBody> m_smokeBodies;
    glm::dvec3 m_wind{0.0}; // light breeze, random direction and strength per launch // vehicle boxes this frame (smoke flows around them)
    std::map<te::u32, glm::dvec3> m_smokeBodyPrev;
    std::vector<SmokePuff> m_smoke; // exhaust puffs (presentation only)
    std::map<te::u32, double> m_smokeEmit;
    te::u32 m_smokeSeed = 12345u;
    PlatformVisuals m_platformVisuals;
    PropVisuals m_propVisuals;
    // Minimap: track as XZ polylines (rebuilt on track change), north = -Z up.
    int m_mapMode = 1; // M cycles: 0 off, 1 minimap, 2 full map
    double m_fullMapRange = 1000.0; // half width of the full map [m], fitted to the track on rebuild
    glm::dvec2 m_mapCenter{0.0};
    glm::dvec2 m_minimapPan{0.0}; // map drag offsets [m]
    glm::dvec2 m_fullMapPan{0.0};
    bool m_showSignalBoxes = true;  // name plates above signal boxes (dev menu)
    bool m_showTrackLabels = false; // track and switch numbers outside the editor (N)
    bool m_showDebugObjects = false; // origin axes, set switch routes, buffer stop boxes
    double m_minimapRange = 400.0; // half width shown [m]
    std::vector<std::vector<glm::dvec2>> m_minimapLines;

    // Frame breakdown: average ms per part of the frame (F1 "Pomiar", log at exit).
    struct ProfileSection {
        const char* name;
        double sum = 0.0, shown = 0.0, total = 0.0, lastSum = 0.0;
    };
    std::vector<ProfileSection> m_profile;
    te::Stopwatch m_profileClock;
    double m_profileWindow = 0.0;
    int m_profileFrames = 0, m_profileShownFrames = 0;
    long long m_profileTotalFrames = 0;
    void profileMark(const char* name);  // time since the previous mark goes to `name`
    void profileFrameEnd(double frameSeconds);
    void logProfile();
    bool m_profileLogged = false;

    // Stats
    std::array<float, 240> m_frameTimes{};
    te::usize m_frameTimeIndex = 0;
    double m_statAccum = 0.0;
    int m_statFrames = 0;
    int m_statTicks = 0;
    double m_statTickMs = 0.0;
    double m_fps = 0.0;
    double m_tps = 0.0;
    double m_avgTickMs = 0.0;
    double m_renderCpuMs = 0.0;
    int m_frameCounter = 0;
};

} // namespace game
