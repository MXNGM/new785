#include "app.hpp"
#include "terrain_height.hpp"
#include "ui_theme.hpp"

#include "te/assets/model785.hpp"
#include "tool_launch.hpp"
#include "vegetation.hpp"

#include <algorithm>
#include <ctime>
#include <chrono>
#include <thread>
#include <random>
#include <vector>

#include "te/dyn/cab_keys.hpp"
#include "te/dyn/vehicle_io.hpp"
#include "te/rail/supported_gauges.hpp"

#include "te/rail/station_layout.hpp"
#include "te/rail/track_profile.hpp"
#include "te/world/mods.hpp"
#include "te/world/scenario_file.hpp"
#include "te/world/station_file.hpp"

#include <fstream>
#include <sstream>

#include "te/platform/sysinfo.hpp"

#include "te/core/log.hpp"
#include "te/core/paths.hpp"
#include "te/core/profiler.hpp"
#include "te/rhi_gl/gl_device.hpp"
#include "te/world/tile_file.hpp"

#include <glm/gtc/quaternion.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma warning(push, 0)
#include <stb_image_write.h>
#pragma warning(pop)

#include <cmath>
#include <cstdlib>
#include <format>
#include <span>
#include <cstring>
#include <numbers>

using te::platform::Key;
using te::platform::MouseButton;
using te::render::rgba;

namespace game {
namespace {
std::optional<std::string> readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Driver's brake valve handle notches: (position, service depth) in handle order.
struct ValveNotch {
    te::dyn::ValvePosition position;
    double service;
    const char* name;
    const char* brief;
};
std::span<const ValveNotch> valveNotches(te::dyn::DriverValve type) {
    using enum te::dyn::ValvePosition;
    static constexpr ValveNotch kFV4a[] = {
        {Lap, 0.0, "Odciecie", "Odc"},         {Fill, 0.0, "Napelnianie", "Nap"},   {Running, 0.0, "Jazda", "J"},
        {Service, 0.0, "Hamowanie 1", "H1"},   {Service, 0.25, "Hamowanie 2", "H2"}, {Service, 0.5, "Hamowanie 3", "H3"},
        {Service, 0.75, "Hamowanie 4", "H4"},  {Service, 1.0, "Hamowanie 5 (pelne)", "H5"}, {Emergency, 0.0, "Nagle", "N"}};
    static constexpr ValveNotch kW[] = {{Lap, 0.0, "Odciecie", "Odc"},
                                        {Fill, 0.0, "Napelnianie", "Nap"},
                                        {Running, 0.0, "Jazda", "J"},
                                        {Service, 0.0, "Hamowanie (trzymaj, potem Odciecie)", "H"},
                                        {Emergency, 0.0, "Nagle", "N"}};
    switch (type) {
    case te::dyn::DriverValve::OerlikonFV4a: return kFV4a;
    case te::dyn::DriverValve::WestinghouseW: return kW;
    default: return {};
    }
}
te::dyn::DriverValve cabValve(const te::dyn::Train& train) {
    for (const auto& v : train.vehicles) {
        if (v.id == train.cab) return v.def.air.driverValve;
    }
    return te::dyn::DriverValve::None;
}
int currentNotch(std::span<const ValveNotch> notches, const te::dyn::AirControls& c) {
    int best = 0;
    double bestErr = 1e9;
    for (int i = 0; i < static_cast<int>(notches.size()); ++i) {
        if (notches[i].position != c.valve) continue;
        const double err = std::abs(notches[i].service - c.service);
        if (err < bestErr) {
            bestErr = err;
            best = i;
        }
    }
    return best;
}

} // namespace

bool App::init() {
    {
        // ASSUMPTION: very light breeze 0.1-0.35 m/s in a random direction, new each launch (smoke drift only)
        std::mt19937 rng(std::random_device{}());
        std::uniform_real_distribution<double> u(0.0, 1.0);
        const double angle = u(rng) * 6.283185307, speed = 0.1 + 0.25 * u(rng);
        m_wind = {std::cos(angle) * speed, 0.0, std::sin(angle) * speed};
    }
    te::platform::WindowDesc wd;
    wd.title = m_options.editorApp ? "785 editor" : "785";
    if (m_options.editorApp) m_options.editor = true;
    wd.vsync = m_options.vsync;
    if (m_options.windowWidth > 0 && m_options.windowHeight > 0) {
        wd.width = m_options.windowWidth;
        wd.height = m_options.windowHeight;
    }
#if defined(TE_ENABLE_ASSERTS)
    wd.debugContext = true;
#endif
    auto window = te::platform::Window::create(wd);
    if (!window) {
        TE_LOG_ERROR("app", "{}", window.error().message);
        return false;
    }
    m_window = std::move(window).value();

    auto device = te::rhi::gl::createDevice({.loader = m_window->glProcLoader(), .debug = wd.debugContext});
    if (!device) {
        TE_LOG_ERROR("app", "{}", device.error().message);
        return false;
    }
    m_device = std::move(device).value();

    auto assets = te::findAssetsDirectory();
    if (!assets) {
        TE_LOG_ERROR("app", "{}", assets.error().message);
        return false;
    }
    auto renderer = te::render::Renderer::create(*m_device, assets.value() / "shaders");
    if (!renderer) {
        TE_LOG_ERROR("app", "Renderer: {}", renderer.error().message);
        return false;
    }
    m_renderer = std::move(renderer).value();
    m_assetsDir = assets.value();
    if (!m_options.editorApp && m_options.screenshotPath.empty()) loadSettings();
    m_sceneryVisuals.setCarpetDistance(m_treeDistance);
    m_treeDistanceApplied = m_treeDistance;
    if (!m_options.screenshotPath.empty() || !m_options.recordDir.empty()) m_fpsLimit = 0; // screenshots / measurements run uncapped
    if (!m_options.driveScript.empty()) {
        std::ifstream in(m_options.driveScript);
        std::string line, what;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            double t = 0.0;
            int a = 0, b = 0;
            if (line.empty() || line[0] == '#' || !(ls >> t >> what >> a)) continue;
            ls >> b;
            if (what == "notch") m_driveScript.emplace_back(t, SetThrottleCommand{static_cast<te::i8>(a)});
            else if (what == "brake") m_driveScript.emplace_back(t, SetBrakeValveCommand{static_cast<te::u8>(a), static_cast<te::u8>(b)});
            else if (what == "horn") m_driveScript.emplace_back(t, SetHornCommand{static_cast<te::u8>(a)});
            else if (what == "independent") m_driveScript.emplace_back(t, SetIndependentBrakeCommand{static_cast<te::u8>(a)});
            else if (what == "reverser") m_driveScript.emplace_back(t, SetReverserCommand{static_cast<te::i8>(a)});
        }
        std::stable_sort(m_driveScript.begin(), m_driveScript.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    }
    if (!m_options.cameraPath.empty()) {
        std::ifstream in(m_options.cameraPath);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            CameraKey k;
            if (line.empty() || line[0] == '#' || !(ls >> k.t >> k.pos.x >> k.pos.y >> k.pos.z >> k.yaw >> k.pitch)) continue;
            m_cameraPath.push_back(k);
        }
        std::sort(m_cameraPath.begin(), m_cameraPath.end(), [](const CameraKey& a, const CameraKey& b) { return a.t < b.t; });
        for (std::size_t i = 1; i < m_cameraPath.size(); ++i) { // unwrap: no spin through +-180 degrees
            while (m_cameraPath[i].yaw - m_cameraPath[i - 1].yaw > glm::pi<double>()) m_cameraPath[i].yaw -= 2.0 * glm::pi<double>();
            while (m_cameraPath[i].yaw - m_cameraPath[i - 1].yaw < -glm::pi<double>()) m_cameraPath[i].yaw += 2.0 * glm::pi<double>();
        }
        TE_LOG_INFO("app", "camera path: {} keys", m_cameraPath.size());
    }
    if (m_options.ps1) m_renderer->setLook(te::render::LookSettings::ps1());
    m_skies = loadSkyList(m_assetsDir);
    m_skyTextures.assign(m_skies.size(), {});
    for (int i = 0; i < static_cast<int>(m_skies.size()); ++i) {
        if (m_skies[static_cast<std::size_t>(i)].name == m_options.sky) selectSky(i);
    }
    if (!m_options.mute && !m_options.editorApp && m_options.screenshotPath.empty() && m_options.recordDir.empty()) {
        m_audio = std::make_unique<te::audio::AudioEngine>();
        m_audio->setMasterVolume(0.45f * m_volume); // ASSUMPTION: headroom, many loops at once clipped
        m_ambientSound.setGain(m_ambientVolume);
        m_locoSound.setGain(m_trainVolume);
        m_ambientSound.load(*m_audio, m_assetsDir);
    }
    loadVehicles();
    loadTurnouts();
    scanStations();
    scanWorlds();
    {
        m_generator.setAssetsDir(m_assetsDir);
        if (m_options.editorApp && m_options.openGenerator) m_generator.open();
        m_worldCreator.setAssetsDir(m_assetsDir);
        std::vector<LauncherStation> creatorStations;
        for (const StationEntry& st : m_stations) creatorStations.push_back({st.first, st.second, m_stationFiles[st.first]});
        m_worldCreator.setStations(std::move(creatorStations));
        if (m_options.editorApp && m_options.openWorldCreator) m_worldCreator.open();
    }
    m_ui = std::make_unique<te::debugui::DebugUi>(*m_window);
    ui::setup(m_assetsDir);
    showLoadingScreen("785");

    m_actions.bind(Action::ThrottleUp, Key::Up);
    m_actions.bind(Action::ThrottleDown, Key::Down);
    m_actions.bind(Action::BrakeMore, Key::Right);
    m_actions.bind(Action::BrakeLess, Key::Left);
    m_actions.bind(Action::EmergencyBrake, Key::Backspace);
    m_actions.bind(Action::IndependentMore, Key::RightBracket);
    m_actions.bind(Action::IndependentLess, Key::LeftBracket);
    m_actions.bind(Action::Releaser, Key::O);
    m_actions.bind(Action::Sand, Key::X);
    m_actions.bind(Action::ToggleLights, Key::L);
    m_actions.bind(Action::Horn, Key::H);
    m_actions.bind(Action::HornHigh, Key::J);
    m_actions.bind(Action::Sand, Key::Kp0);
    // Numpad (NumLock on): 9/3 main brake valve towards release / braking, 6 back to Jazda,
    // 7/1 independent brake off / on, 4 releaser (held), +/- controller.
    m_actions.bind(Action::BrakeLess, Key::Kp9);
    m_actions.bind(Action::BrakeMore, Key::Kp3);
    m_actions.bind(Action::BrakeRunning, Key::Kp6);
    m_actions.bind(Action::IndependentLess, Key::Kp7);
    m_actions.bind(Action::IndependentMore, Key::Kp1);
    m_actions.bind(Action::Releaser, Key::Kp4);
    m_actions.bind(Action::ThrottleUp, Key::KpAdd);
    m_actions.bind(Action::ThrottleDown, Key::KpSubtract);
    m_actions.bind(Action::ReverserForward, Key::PageUp);
    m_actions.bind(Action::ReverserBackward, Key::PageDown);
    m_actions.bind(Action::TogglePause, Key::P);
    m_actions.bind(Action::ToggleVsync, Key::V);
    m_actions.bind(Action::ToggleDebugPanel, Key::F1);
    m_actions.bind(Action::Quit, Key::Escape);
    m_actions.bind(Action::MoveForward, Key::W);
    m_actions.bind(Action::MoveBack, Key::S);
    m_actions.bind(Action::MoveLeft, Key::A);
    m_actions.bind(Action::MoveRight, Key::D);
    m_actions.bind(Action::MoveUp, Key::E);
    m_actions.bind(Action::MoveDown, Key::Q);
    m_actions.bind(Action::MoveFast, Key::LeftShift);
    m_actions.bind(Action::ToggleSwitchAhead, Key::T);
    m_actions.bind(Action::ToggleFollowCamera, Key::C);
    m_actions.bind(Action::ToggleMinimap, Key::M);
    m_actions.bind(Action::ToggleTrackLabels, Key::N);
    m_actions.bind(Action::ToggleEditor, Key::Tab);

    buildTestScene();
    const std::string defaultMap = "maps/test.785t";
    std::strncpy(m_mapPathBuf.data(), m_options.mapPath.empty() ? defaultMap.c_str() : m_options.mapPath.c_str(),
                 m_mapPathBuf.size() - 1);
    const auto mapPath = resolveMapPath(m_mapPathBuf.data());
    if (!m_options.world.empty()) {
        buildWorld(m_options.world);
    } else if (!m_options.station.empty()) {
        buildStation(m_options.station);
    } else if (!m_options.mapPath.empty() || std::filesystem::exists(mapPath)) {
        loadMap(mapPath);
    }
    setCameraPreset(m_options.cameraPreset);
    setEditorActive(m_options.editor);
    m_showDebugPanel = m_debugPanelSaved && !m_options.hideUi && !m_options.editorApp && !m_options.noDebug;
    m_showDashboard = m_options.dashboard;
    m_launcherActive = m_options.launcher || m_options.menu || (m_options.station.empty() && m_options.world.empty() && m_options.mapPath.empty() &&
                                              m_options.screenshotPath.empty() && m_options.recordDir.empty() && !m_options.editor);
    if (m_options.depot) {
        m_launcherActive = false;
        startDepot();
    } else if (!m_options.scenarioPath.empty()) {
        if (auto sc = te::world::loadScenarioFile(m_options.scenarioPath)) {
            m_launcherActive = false;
            if (m_options.editor) startScenario(sc.value());
            else m_pendingScenario = std::move(sc).value();
        } else {
            TE_LOG_ERROR("app", "{}", sc.error().message);
        }
    }
    if (m_launcherActive) {
        showLoadingScreen("785");
        initLauncher();
    }
    if (m_options.autostart) m_commands.push(1, 0, AutostartCommand{m_sim.cabVehicle()});
    if (!m_options.loco.empty() && m_options.loco != "sm42") {
        TE_LOG_WARN("app", "--loco {}: only SM42 (1435 mm) is supported now", m_options.loco);
    }
    m_showCabPanel = m_options.cabPanel;
    if (m_options.lights != 0) m_commands.push(1, 0, SetLightsCommand{m_options.lights == 1 ? kLightsDrive : m_options.lights == 2 ? kLightsAllWhite : static_cast<te::u16>(m_options.lights)});
    if (m_options.throttle != 0) {
        m_commands.push(1, 0, SetReverserCommand{static_cast<te::i8>(m_options.throttle > 0 ? 1 : -1)});
        m_commands.push(1, 0, SetThrottleCommand{static_cast<te::i8>(std::abs(m_options.throttle))});
    }
    return true;
}

// User settings kept between launches (look and smoke sliders): "key value" per line.
static std::filesystem::path settingsPath(const std::filesystem::path& assets) { return assets / "mods" / "settings.txt"; }

void App::loadSettings() {
    std::ifstream in(settingsPath(m_assetsDir));
    if (!in) return;
    te::render::LookSettings look = m_renderer->look();
    SmokeSettings& sm = m_smokeSettings;
    const std::map<std::string, float*> floats{
        {"look.exposure", &look.exposure}, {"look.saturation", &look.saturation}, {"look.sun", &look.sun},
        {"look.ambient", &look.ambient}, {"look.haze", &look.haze}, {"look.bloom", &look.bloom},
        {"look.bloom_threshold", &look.bloomThreshold}, {"look.warmth", &look.warmth}, {"look.color_levels", &look.colorLevels},
        {"look.dither", &look.dither}, {"look.sun_rays", &look.sunRays}, {"smoke.density", &sm.density},
        {"smoke.opacity", &sm.opacity}, {"smoke.size", &sm.size}, {"smoke.darkness", &sm.darkness}, {"smoke.rise", &sm.rise},
        {"smoke.life", &sm.life}, {"smoke.cold", &sm.cold}};
    const std::map<std::string, bool*> flags{
        {"look.vertex_snap", &look.vertexSnap}, {"look.nearest_textures", &look.nearestTextures}, {"look.fxaa", &look.fxaa}};
    std::string line, key;
    double value = 0.0;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        if (line.empty() || line[0] == '#' || !(ls >> key >> value)) continue;
        if (const auto f = floats.find(key); f != floats.end()) *f->second = static_cast<float>(value);
        else if (const auto b = flags.find(key); b != flags.end()) *b->second = value != 0.0;
        else if (key == "look.lines") look.lines = static_cast<te::u32>(std::max(0.0, value));
        else if (key == "fps_limit") m_fpsLimit = std::clamp(static_cast<int>(value), 0, 1000);
        else if (key == "volume") m_volume = std::clamp(static_cast<float>(value), 0.f, 1.f);
        else if (key == "volume.ambient") m_ambientVolume = std::clamp(static_cast<float>(value), 0.f, 1.f);
        else if (key == "volume.train") m_trainVolume = std::clamp(static_cast<float>(value), 0.f, 1.f);
        else if (key == "trees.distance") m_treeDistance = std::clamp(static_cast<float>(value), 300.f, 4000.f);
        else if (key == "vsync") m_window->setVsync(value != 0.0);
        else if (key == "fullscreen") m_window->setFullscreen(value != 0.0);
        else if (key == "debug_panel") m_debugPanelSaved = value != 0.0;
    }
    m_renderer->setLook(look);
}

void App::saveSettings() {
    const te::render::LookSettings& l = m_renderer->look();
    const SmokeSettings& s = m_smokeSettings;
    const std::pair<const char*, double> values[] = {
        {"look.exposure", l.exposure}, {"look.saturation", l.saturation}, {"look.sun", l.sun}, {"look.ambient", l.ambient},
        {"look.haze", l.haze}, {"look.bloom", l.bloom}, {"look.bloom_threshold", l.bloomThreshold}, {"look.warmth", l.warmth},
        {"look.color_levels", l.colorLevels}, {"look.dither", l.dither}, {"look.sun_rays", l.sunRays},
        {"look.vertex_snap", l.vertexSnap ? 1.0 : 0.0}, {"look.nearest_textures", l.nearestTextures ? 1.0 : 0.0},
        {"look.fxaa", l.fxaa ? 1.0 : 0.0}, {"look.lines", static_cast<double>(l.lines)}, {"smoke.density", s.density},
        {"smoke.opacity", s.opacity}, {"smoke.size", s.size}, {"smoke.darkness", s.darkness}, {"smoke.rise", s.rise},
        {"smoke.life", s.life}, {"smoke.cold", s.cold}, {"fps_limit", static_cast<double>(m_fpsLimit)},
        {"volume", static_cast<double>(m_volume)}, {"volume.ambient", static_cast<double>(m_ambientVolume)},
        {"volume.train", static_cast<double>(m_trainVolume)}, {"trees.distance", static_cast<double>(m_treeDistance)}, {"vsync", m_window->vsync() ? 1.0 : 0.0}, {"fullscreen", m_window->fullscreen() ? 1.0 : 0.0},
        {"debug_panel", m_debugPanelSaved ? 1.0 : 0.0}};
    std::ofstream out(settingsPath(m_assetsDir));
    out << "# 785 settings (F1 sliders), written by the game\n";
    for (const auto& [key, value] : values) out << key << ' ' << value << '\n';
}

static std::filesystem::path lastScenarioPath(const std::filesystem::path& assets) {
    return assets / "mods" / "scenarios" / "last.scn";
}

void App::enterEditorMode(int tool) {
    m_options.editorApp = true;
    m_options.editor = true;
    m_editorEmbedded = true;
    m_launcherActive = false;
    m_depot = false;
    m_sim.setViewOnly(false);
    m_showDebugPanel = false;
    m_toolOnly = tool != 0;
    if (tool == 1) {
        m_generator.open();
        return;
    }
    if (tool == 2) {
        m_worldCreator.open();
        return;
    }
    if (m_stationPath.empty() && !m_stations.empty()) buildStation(m_stations.front().first);
    setEditorActive(true);
    setCameraPreset("plan");
}

void App::leaveEditorMode() {
    m_toolOnly = false;
    m_editorEmbedded = false;
    m_options.editorApp = false;
    m_options.editor = false;
    setEditorActive(false);
    returnToLauncher();
}

void App::initLauncher() {
    std::vector<LauncherStation> stations;
    for (const StationEntry& s : m_stations) stations.push_back({s.first, s.second, m_stationFiles[s.first]});
    m_launcher.setVehicles(&m_sim.vehicles());
    m_launcher.setVehicleSkins(&m_vehicleSkins);
    m_launcher.setVehiclesDir(m_assetsDir / "mods" / "vehicles");
    m_import.setVehiclesDir(m_assetsDir / "mods" / "vehicles");
    m_launcher.setStations(stations);
    m_launcher.setConfigDir(m_assetsDir / "mods" / "scenarios" / "configs");
    m_journey.setVehicles(&m_sim.vehicles());
    m_journey.setVehicleSkins(&m_vehicleSkins);
    m_journey.setVehiclesDir(m_assetsDir / "mods" / "vehicles");
    m_journey.setCacheDir(m_assetsDir / "cache" / "journey");
    m_journey.setStations(std::move(stations));
    std::vector<LauncherStation> worlds;
    for (const StationEntry& w : m_worlds) worlds.push_back({w.first, w.second, m_worldFiles[w.first]});
    m_journey.setWorlds(std::move(worlds));
    if (auto last = te::world::loadScenarioFile(lastScenarioPath(m_assetsDir))) {
        te::world::Scenario sc = std::move(last).value();
        std::erase_if(sc.consists, [&](const te::world::ScenarioConsist& c) {
            return std::any_of(c.vehicles.begin(), c.vehicles.end(), [&](const std::string& v) { return !m_sim.vehicles().contains(v); });
        });
        for (te::world::ScenarioConsist& c : sc.consists) {
            for (std::size_t k = 0; k < c.vehicles.size(); ++k) {
                if (k < c.skins.size() && !c.skins[k].empty()) {
                    const auto sk = m_vehicleSkins.find(c.vehicles[k]);
                    const bool known = sk != m_vehicleSkins.end() &&
                                       std::any_of(sk->second.begin(), sk->second.end(), [&](const te::assets::SkinEntry& e) { return e.stem == c.skins[k]; });
                    if (!known) c.skins[k].clear();
                }
            }
        }
        m_journey.select(sc.station);
        m_launcher.setScenario(std::move(sc));
    }
    m_journeyOpen = m_options.newJourney;
    m_journey.setStep(m_options.journeyStep);
    if (!m_options.journeyWorld.empty()) m_journey.selectWorld(m_options.journeyWorld);
}

void App::startFromLauncher() { startScenario(m_launcher.scenario()); }

void App::startScenario(const te::world::Scenario& scenario) {
    m_depot = false;
    m_sim.setViewOnly(false);
    if (!scenario.world.empty()) buildWorld(scenario.world);
    else buildStation(scenario.station);
    finishScenario(scenario);
}

void App::finishScenario(const te::world::Scenario& scenario) {
    for (const te::world::ScenarioSwitch& sw : scenario.switches) {
        if (sw.node < m_sim.track().nodes().size() && m_sim.track().node(sw.node).kind == te::rail::NodeKind::Switch &&
            (m_sim.track().node(sw.node).state == te::rail::SwitchState::Diverging) != sw.diverging)
            toggleSwitch(sw.node);
    }
    std::string error;
    if (!m_sim.applyScenario(scenario, error)) {
        m_mapMessage = "scenario: " + error;
        TE_LOG_WARN("app", "{}", m_mapMessage);
    }
    std::error_code ec;
    std::filesystem::create_directories(lastScenarioPath(m_assetsDir).parent_path(), ec);
    if (auto r = m_options.recordDir.empty() ? te::world::saveScenarioFile(lastScenarioPath(m_assetsDir), scenario) : te::Result<bool>(true); !r) {
        TE_LOG_WARN("app", "{}", r.error().message);
    }
    m_launcherActive = false;
    if (m_sim.hasVehicle()) setCameraPreset("train");
    else {
        setCameraPreset("origin");
        if (!m_sim.track().segments().empty()) {
            te::rail::TrackPosition at{0, 0.0, 1};
            if (!scenario.consists.empty()) at = scenario.consists.front().front;
            const glm::dvec3 p = m_sim.track().worldPosition(at);
            m_camera.position = p + glm::dvec3(0.0, 35.0, 0.0);
            m_camera.pitch = -1.45f;
        }
    }
    if (m_options.autostart && m_sim.hasVehicle()) m_commands.push(m_sim.currentTick() + 1, 0, AutostartCommand{m_sim.cabVehicle()});
}

void App::startDepot() {
    leaveWorld();
    te::rail::TrackNetwork net;
    net.addSegment(te::rail::CubicCurve::straight({0.0, kTrackHeight, -70.0}, {0.0, kTrackHeight, 70.0}), te::rail::kGauge1435);
    m_sim.resetTrack(std::move(net), te::rail::TrackPosition{0, 80.0, 1});
    m_sim.resetProps({});
    m_sim.resetZones({});
    m_sim.resetFences({});
    setScenery({}, {});
    m_stationName = "Lokomotywownia";
    m_sim.setViewOnly(true);
    m_depot = true;
    m_showDebugPanel = false;
    m_launcherActive = false;
    std::string veh = m_options.depotVehicle, skin;
    if (const auto at = veh.find('@'); at != std::string::npos) {
        skin = veh.substr(at + 1);
        veh.resize(at);
    }
    if ((veh.empty() || !m_vehicleSkins.contains(veh)) && !m_vehicleSkins.empty()) veh = m_vehicleSkins.begin()->first;
    if (!veh.empty()) placeDepotVehicle(veh, skin);
    setCameraPreset(m_options.cameraPreset == "cab" || m_options.cameraPreset.starts_with("at:") ? m_options.cameraPreset : std::string("train"));
}

void App::placeDepotVehicle(const std::string& vehicle, const std::string& skin) {
    te::world::Scenario s;
    te::world::ScenarioConsist c;
    c.front = te::rail::TrackPosition{0, 80.0, 1};
    c.vehicles = {vehicle};
    c.skins = {skin};
    c.player = true;
    c.handbrake = true;
    s.consists.push_back(std::move(c));
    std::string error;
    if (!m_sim.applyScenario(s, error)) m_mapMessage = "Lokomotywownia: " + error;
    m_depotVehicle = vehicle;
    m_depotSkin = skin;
    m_commands.push(m_sim.currentTick() + 1, 0, LocoSwitchCommand{m_sim.cabVehicle(), LocoSwitch::Battery, true});
}

void App::drawDepotWindow() {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x - 330.f, 10.f}, ImGuiCond_Appearing);
    ImGui::SetNextWindowSize({320.f, display.y - 20.f}, ImGuiCond_Appearing);
    ImGui::Begin("Lokomotywownia");
    ImGui::TextWrapped("C: kamera na pojazd / w kabinie. L: swiatla. Jazda wylaczona.");
    if (ImGui::Button("Wroc do menu (Esc)")) returnToLauncher();
    ImGui::Separator();
    std::string removeVehicle, removeVehicleOf, removePainting;
    for (const auto& [stem, skins] : m_vehicleSkins) {
        const bool current = stem == m_depotVehicle;
        if (current) ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 40.f;
        const bool open = ImGui::TreeNode(stem.c_str());
        ImGui::SameLine(right);
        ImGui::PushID(stem.c_str());
        if (ImGui::SmallButton("usun")) m_depotConfirm = stem;
        ImGui::PopID();
        if (!open) continue;
        if (skins.empty() && ImGui::Selectable("(bez malowania)", current)) placeDepotVehicle(stem, {});
        for (const te::assets::SkinEntry& e : skins) {
            ImGui::PushID(e.stem.c_str());
            const std::string label = (e.number.empty() ? e.stem : e.number) + (e.model.empty() ? "" : "  [" + e.model + "]");
            if (ImGui::Selectable(label.c_str(), current && e.stem == m_depotSkin, 0, {ImGui::GetContentRegionAvail().x - 30.f, 0.f})) {
                placeDepotVehicle(stem, e.stem);
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(skins.size() < 2);
            if (ImGui::SmallButton("x")) m_depotConfirm = stem + "@" + e.stem;
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (!m_depotConfirm.empty()) ImGui::OpenPopup("depotConfirm");
    if (ImGui::BeginPopupModal("depotConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const auto at = m_depotConfirm.find('@');
        const bool painting = at != std::string::npos;
        const std::string veh = m_depotConfirm.substr(0, at);
        if (painting) {
            ImGui::Text("Usunac malowanie %s z pojazdu %s?", m_depotConfirm.substr(at + 1).c_str(), veh.c_str());
        } else {
            ImGui::Text("Usunac pojazd %s razem z folderem?", veh.c_str());
            if (const auto d = m_vehicleDirs.find(veh); d != m_vehicleDirs.end()) ImGui::TextDisabled("%s", d->second.string().c_str());
        }
        ImGui::TextDisabled("Tego nie da sie cofnac.");
        if (ImGui::Button("Usun", {100.f, 0.f})) {
            if (painting) {
                removePainting = m_depotConfirm.substr(at + 1);
                removeVehicleOf = veh;
            } else {
                removeVehicle = veh;
            }
            m_depotConfirm.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Anuluj", {100.f, 0.f})) {
            m_depotConfirm.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::End();
    if (!removeVehicle.empty() || !removePainting.empty()) {
        const std::string veh = removeVehicle.empty() ? removeVehicleOf : removeVehicle;
        const auto d = m_vehicleDirs.find(veh);
        if (d != m_vehicleDirs.end()) {
            std::error_code ec;
            if (!removeVehicle.empty()) {
                std::filesystem::remove_all(d->second, ec);
            } else if (auto r = te::assets::removeSkin(d->second / "model", removePainting); !r) {
                m_mapMessage = r.error().message;
            }
        }
        reloadVehicles();
        if (m_vehicleSkins.contains(m_depotVehicle)) {
            const auto& skins = m_vehicleSkins[m_depotVehicle];
            const bool still = std::any_of(skins.begin(), skins.end(), [&](const te::assets::SkinEntry& e) { return e.stem == m_depotSkin; });
            placeDepotVehicle(m_depotVehicle, still ? m_depotSkin : std::string{});
        } else if (!m_vehicleSkins.empty()) {
            placeDepotVehicle(m_vehicleSkins.begin()->first, {});
        }
    }
}

void App::reloadVehicles() {
    m_modelPaths.clear();
    m_vehicleModels.clear();
    loadVehicles();
}

void App::scanStations() {
    m_stations.clear();
    const std::filesystem::path dir = m_assetsDir / "mods" / "stations";
    m_stationFiles.clear();
    for (const std::filesystem::path& file : te::world::scanModFiles(dir, ".stn")) {
        // Display name from the "station" record near the top, else the file stem.
        std::string name = file.stem().string();
        std::ifstream in(file);
        std::string line;
        bool supported = true;
        bool named = false;
        for (int n = 0; std::getline(in, line); ++n) {
            if (!named && n < 10 && line.rfind("station ", 0) == 0) {
                name = line.substr(8);
                while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
                for (char& c : name) c = c == '_' ? ' ' : c;
                named = true;
            } else if (line.rfind("gauge ", 0) == 0) {
                if (!te::rail::isSupportedGauge(std::atof(line.c_str() + 6))) supported = false;
            }
        }
        if (!supported) {
            TE_LOG_INFO("app", "station {} skipped: gauge not supported (only 1435 mm)", file.stem().string());
            continue;
        }
        m_stations.push_back({file.stem().string(), name});
        m_stationFiles[file.stem().string()] = file;
    }
    std::sort(m_stations.begin(), m_stations.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
}

void App::scanWorlds() {
    m_worlds.clear();
    m_worldFiles.clear();
    for (const std::filesystem::path& file : te::world::scanModFiles(m_assetsDir / "mods" / "worlds", ".wld")) {
        std::string name = file.stem().string();
        if (auto w = te::world::loadWorldFile(file); w && !w.value().name.empty()) name = w.value().name;
        m_worlds.push_back({file.stem().string(), name});
        m_worldFiles[file.stem().string()] = file;
    }
    std::sort(m_worlds.begin(), m_worlds.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
}

bool App::buildWorld(const std::string& stem) {
    if (insideUiFrame()) {
        m_deferredLoad = [this, stem] { buildWorld(stem); };
        return true;
    }
    showLoadingScreen(worldTitle(stem));
    stopStreaming();
    const auto file = m_worldFiles.find(stem);
    if (file == m_worldFiles.end()) {
        m_mapMessage = "unknown world: " + stem + " (assets/mods/worlds/*.wld)";
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return false;
    }
    auto world = te::world::loadWorldFile(file->second);
    if (!world) {
        m_mapMessage = world.error().message;
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return false;
    }
    std::vector<te::world::StationFile> stations;
    for (const te::world::WorldTile& t : world.value().tiles) {
        const auto path = m_stationFiles.find(t.station);
        if (path == m_stationFiles.end()) {
            m_mapMessage = std::format("world {}: no station {}", stem, t.station);
            TE_LOG_ERROR("app", "{}", m_mapMessage);
            return false;
        }
        auto st = te::world::loadStationFile(path->second);
        if (!st) {
            m_mapMessage = st.error().message;
            TE_LOG_ERROR("app", "{}", m_mapMessage);
            return false;
        }
        stations.push_back(std::move(st).value());
    }
    auto assembled = te::world::assembleWorld(world.value(), std::move(stations));
    if (!assembled) {
        m_mapMessage = std::format("world {}: {}", stem, assembled.error().message);
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return false;
    }
    te::world::AssembledWorld& aw = assembled.value();
    const auto errors = aw.net.validate();
    TE_LOG_INFO("app", "world {}: {} tiles, {} segments, {} validation messages", stem, aw.tiles.size(), aw.net.segments().size(), errors.size());
    for (std::size_t i = 0; i < errors.size() && i < 10; ++i) TE_LOG_WARN("app", "{}", errors[i]);
    m_sim.resetTrack(std::move(aw.net), aw.start, std::move(aw.platforms));
    m_worldStem = stem;
    m_worldTiles = std::move(aw.tiles);
    m_worldConnectors = std::move(aw.openConnectors);
    m_worldActive.assign(m_worldTiles.size(), false);
    m_stationPath.clear();
    m_stationName = world.value().name.empty() ? stem : world.value().name;
    m_stationStart = aw.start;
    if (m_editorActive) setEditorActive(false);
    glm::dvec2 lo(1e18), hi(-1e18);
    for (const te::world::WorldTileData& t : m_worldTiles) {
        lo = glm::min(lo, t.lo);
        hi = glm::max(hi, t.hi);
    }
    m_mapCenter = (lo + hi) * 0.5;
    for (std::size_t i = 0; i < aw.places.size(); ++i) {
        TE_LOG_INFO("app", "  tile {} {}: x {:.1f} z {:.1f} yaw {:.1f}", i, m_worldTiles[i].station, aw.places[i].x, aw.places[i].z, aw.places[i].yawDeg);
    }
    refreshWorldScenery(m_sim.track().worldPosition(aw.start), true);
    m_mapMessage = m_stationName + " loaded.";
    setCameraPreset(m_options.cameraPreset == "cab" || m_options.cameraPreset.starts_with("at:") ? m_options.cameraPreset : std::string("train"));
    return true;
}

void App::stopStreaming() {
    if (m_streamer.active()) m_streamer.stop(*m_renderer);
    m_streamScenery.reset();
}

void App::materializeStreamed() {
    if (!m_streamer.active()) return;
    const std::shared_ptr<te::world::Scenery> full = m_streamScenery;
    stopStreaming();
    if (!full) return;
    te::world::Scenery s = *full;
    m_sim.resetZones(std::move(s.zones));
    m_sim.resetFences(std::move(s.fences));
    s.zones.clear();
    s.fences.clear();
    s.props.clear();
    m_sceneryVisuals.setConnectorStrips(true);
    setScenery(std::move(s), m_connectors);
}

bool App::applyLoadedMap(LoadedMap& map) {
    if (!map.error.empty()) {
        m_mapMessage = map.error;
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        ui::toast(map.error, true);
        return false;
    }
    const double started = te::nowSeconds();
    leaveWorld();
    if (m_editorActive) setEditorActive(false);
    m_depot = false;
    m_sim.setViewOnly(false);
    TE_LOG_INFO("app", "{}: {} segments, {} validation messages", map.stem, map.net.segments().size(), map.validation.size());
    for (std::size_t i = 0; i < map.validation.size() && i < 10; ++i) TE_LOG_WARN("app", "{}", map.validation[i]);
    auto track = std::make_shared<const te::rail::TrackNetwork>(map.net);
    const bool hasStart = map.start.segment != te::rail::kInvalidId && map.start.segment < map.net.segments().size();
    m_sim.resetTrack(std::move(map.net), hasStart ? map.start : te::rail::TrackPosition{}, std::move(map.platforms));
    m_sim.resetProps(std::move(map.props));
    m_sim.resetZones({});
    m_sim.resetFences({});
    setScenery({}, map.connectors);
    if (!map.world && map.full) applyTerrain(map.full->terrain);
    if (m_grassJob.valid()) m_grassJob.get();
    m_grassField.use(map.vegetation);
    m_grassDirty = true;
    m_ambientSound.setTrees(map.treePositions);
    m_stationName = map.name;
    m_stationStart = map.start;
    if (map.world) {
        m_worldStem = map.stem;
        m_worldTiles = std::move(map.tiles);
        m_worldConnectors = map.connectors;
        m_worldActive.assign(m_worldTiles.size(), true);
        m_stationPath.clear();
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const te::world::WorldTileData& t : m_worldTiles) {
            lo = glm::min(lo, t.lo);
            hi = glm::max(hi, t.hi);
        }
        m_mapCenter = (lo + hi) * 0.5;
    } else {
        m_stationPath = map.stationPath;
        const std::string mapPath = "maps/" + map.stem + ".785t";
        m_mapPathBuf.fill('\0');
        std::strncpy(m_mapPathBuf.data(), mapPath.c_str(), m_mapPathBuf.size() - 1);
    }
    m_streamScenery = map.full;
    m_sceneryVisuals.prepareChunks(*m_renderer, m_assetsDir);
    m_trackVisuals.prepare(*m_renderer, m_assetsDir);
    m_streamer.start(map.store, std::move(track), &m_sceneryVisuals, &m_trackVisuals, map.vegetation);
    m_streamFocus = hasStart ? m_sim.track().worldPosition(map.start) : glm::dvec3(0.0);
    m_mapMessage = map.name + " loaded.";
    TE_LOG_INFO("app", "map {} applied in {:.0f} ms", map.stem, (te::nowSeconds() - started) * 1000.0);
    return true;
}

void App::leaveWorld() {
    stopStreaming();
    m_worldStem.clear();
    m_worldTiles.clear();
    m_worldConnectors.clear();
    m_worldActive.clear();
}

// Scenery of the tiles near `at` only: built when one comes within range, dropped when far away.
void App::refreshWorldScenery(const glm::dvec3& at, bool force) {
    if (m_treeDistance != m_treeDistanceApplied && te::nowSeconds() - m_treeDistanceAt > 0.4) {
        m_treeDistanceApplied = m_treeDistance;
        m_sceneryVisuals.setCarpetDistance(m_treeDistance);
        if (m_streamer.active()) {
            m_streamer.reloadNear(*m_renderer);
        } else {
            m_sceneryVisuals.rebuild(*m_renderer, m_scenery, m_sim.track(), m_connectors, m_assetsDir);
            m_zoneVersionSeen = 0;
        }
    }
    if (m_streamer.active()) {
        m_streamer.update(*m_renderer, at, 0.004);
        return;
    }
    if (m_worldStem.empty()) return;
    constexpr double kLoad = 2500.0, kDrop = 3500.0;
    bool changed = force;
    for (std::size_t i = 0; i < m_worldTiles.size(); ++i) {
        const te::world::WorldTileData& t = m_worldTiles[i];
        const double dx = std::max({t.lo.x - at.x, 0.0, at.x - t.hi.x});
        const double dz = std::max({t.lo.y - at.z, 0.0, at.z - t.hi.y});
        const double d = std::hypot(dx, dz);
        const bool want = m_worldActive[i] ? d < kDrop : d < kLoad;
        if (want != m_worldActive[i]) {
            m_worldActive[i] = want;
            changed = true;
        }
    }
    if (!changed) return;
    te::world::Scenery all;
    for (std::size_t i = 0; i < m_worldTiles.size(); ++i) {
        if (!m_worldActive[i]) continue;
        const te::world::Scenery& s = m_worldTiles[i].scenery;
        all.ground.insert(all.ground.end(), s.ground.begin(), s.ground.end());
        all.roads.insert(all.roads.end(), s.roads.begin(), s.roads.end());
        all.buildings.insert(all.buildings.end(), s.buildings.begin(), s.buildings.end());
        all.trees.insert(all.trees.end(), s.trees.begin(), s.trees.end());
        all.fences.insert(all.fences.end(), s.fences.begin(), s.fences.end());
        all.zones.insert(all.zones.end(), s.zones.begin(), s.zones.end());
        all.props.insert(all.props.end(), s.props.begin(), s.props.end());
        all.paint.insert(all.paint.end(), s.paint.begin(), s.paint.end());
    }
    std::sort(all.paint.begin(), all.paint.end(), [](const te::world::PaintCell& a, const te::world::PaintCell& b) { return a.z != b.z ? a.z < b.z : a.x < b.x; });
    const double started = te::nowSeconds();
    m_sim.resetProps(std::move(all.props));
    m_sim.resetZones(std::move(all.zones));
    m_sim.resetFences(std::move(all.fences));
    all.props.clear();
    all.zones.clear();
    all.fences.clear();
    m_sceneryVisuals.setConnectorStrips(false);
    setScenery(std::move(all), m_worldConnectors);
    TE_LOG_INFO("app", "world scenery: {} of {} tiles, {:.0f} ms", std::count(m_worldActive.begin(), m_worldActive.end(), true), m_worldTiles.size(),
                (te::nowSeconds() - started) * 1000.0);
}

// A station from assets/mods/stations: `name` = file stem, or its start ("czestochowa").
bool App::insideUiFrame() const {
    const ImGuiContext* g = ImGui::GetCurrentContext();
    return g && g->WithinFrameScope;
}

void App::showLoadingScreen(const std::string& title) {
    if (!m_ui || !m_window || insideUiFrame()) return;
    for (int i = 0; i < 2; ++i) {
        m_window->pollEvents();
        m_ui->beginFrame();
        MainMenu::drawLoading(title, -1.f);
        m_ui->endFrame();
        m_window->swapBuffers();
    }
}

void App::buildStation(const std::string& name) {
    if (insideUiFrame()) {
        m_deferredLoad = [this, name] { buildStation(name); };
        return;
    }
    showLoadingScreen(stationTitle(name));
    leaveWorld();
    const StationEntry* found = nullptr;
    for (const StationEntry& s : m_stations) {
        if (s.first == name) found = &s;
    }
    for (const StationEntry& s : m_stations) {
        if (!found && s.first.rfind(name, 0) == 0) found = &s;
    }
    const StationEntry direct{name, name};
    if (!found && std::filesystem::exists(m_assetsDir / "mods" / "stations" / (name + ".stn"))) {
        m_stationFiles[name] = m_assetsDir / "mods" / "stations" / (name + ".stn");
        found = &direct;
    }
    if (!found) {
        m_mapMessage = "unknown station: " + name + " (assets/mods/stations/*.stn)";
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return;
    }
    auto st = te::world::loadStationFile(m_stationFiles[found->first]);
    if (!st) {
        m_mapMessage = st.error().message;
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return;
    }
    if (const auto bad = te::rail::firstUnsupportedGauge(st.value().net)) {
        m_mapMessage = std::format("station {}: gauge {:.0f} mm not supported (only 1435 mm)", st.value().name, *bad * 1000.0);
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return;
    }
    const auto errors = st.value().net.validate();
    TE_LOG_INFO("app", "{}: {} segments, {} nodes, {} validation messages, {} platform pieces", st.value().name,
                st.value().net.segments().size(), st.value().net.nodes().size(), errors.size(),
                st.value().platforms.size());
    for (std::size_t i = 0; i < errors.size() && i < 10; ++i) TE_LOG_WARN("app", "{}", errors[i]);
    const bool hasStart = st.value().start.segment != te::rail::kInvalidId && !m_options.editor && !m_options.editorApp && !m_editorActive;
    if (hasStart) {
        m_sim.resetTrack(std::move(st.value().net), st.value().start, std::move(st.value().platforms));
    } else {
        m_sim.resetTrack(std::move(st.value().net), {}, std::move(st.value().platforms));
    }
    for (const te::world::Connector& c : st.value().connectors) {
        if (const std::string bad = te::world::validateConnector(m_sim.track(), c); !bad.empty()) TE_LOG_WARN("app", "{}", bad);
    }
    m_sim.resetProps(std::move(st.value().scenery.props));
    m_sim.resetZones(std::move(st.value().scenery.zones));
    m_sim.resetFences(std::move(st.value().scenery.fences));
    st.value().scenery.fences.clear();
    m_stationPath = m_stationFiles[found->first];
    m_stationName = st.value().name;
    m_stationStart = st.value().start;
    setScenery(std::move(st.value().scenery), std::move(st.value().connectors));
    const std::string mapPath = "maps/" + found->first + ".785t";
    m_mapPathBuf.fill('\0');
    std::strncpy(m_mapPathBuf.data(), mapPath.c_str(), m_mapPathBuf.size() - 1);
    m_mapMessage = st.value().name + " loaded. Save to keep it as a map.";
    setCameraPreset(m_options.cameraPreset == "cab" || m_options.cameraPreset.starts_with("at:") ? m_options.cameraPreset : std::string("train"));
}

void App::saveStation() {
    te::world::StationFile st;
    st.name = m_stationName;
    st.net = m_sim.track();
    if (m_stationStart.segment < st.net.segments().size()) st.start = m_stationStart;
    st.platforms = m_sim.platforms();
    st.scenery = m_scenery;
    st.scenery.props = m_sim.props();
    st.scenery.zones = m_sim.zones();
    st.scenery.fences = m_sim.fences();
    st.scenery.paint = m_sim.paint();
    int dropped = 0;
    for (const te::world::Connector& c : m_connectors) {
        if (te::world::validateConnector(st.net, c).empty()) st.connectors.push_back(c);
        else ++dropped;
    }
    const auto ok = te::world::saveStationFile(m_stationPath, st);
    m_mapMessage = ok ? std::format("Zapisano {}{}", m_stationPath.filename().string(), dropped ? std::format(", usunięte złącza niepasujące do toru: {}", dropped) : "")
                      : "Nie zapisano: " + ok.error().message;
    TE_LOG_INFO("app", "{}", m_mapMessage);
}

void App::applyTerrain(const te::world::Terrain& terrain) {
    setTerrain(terrain);
    float lowest = 0.f;
    for (const float v : terrain.h) lowest = std::min(lowest, v);
    m_renderer->setGridDrop(-lowest + 2.f);
}

void App::setScenery(te::world::Scenery scenery, std::vector<te::world::Connector> connectors) {
    m_scenery = std::move(scenery);
    m_connectors = std::move(connectors);
    m_sim.resetObjects(m_scenery.roads, m_scenery.buildings, m_scenery.trees);
    m_sim.resetPaint(m_scenery.paint);
    m_objectVersionSeen = m_sim.objectVersion();
    applyTerrain(m_scenery.terrain);
    m_sceneryVisuals.rebuild(*m_renderer, m_scenery, m_sim.track(), m_connectors, m_assetsDir);
}

void App::setCameraPreset(const std::string& name) {
    if (name != "plan" && m_planView) {
        m_planView = false;
        m_camera.orthoHeight = 0.f;
    }
    m_followTrain = name == "train" || name == "cab";
    m_cabCamera = name == "cab";
    if (m_cabCamera) {
        m_cabAim = true;
        m_camera.pitch = -0.15f;
        return;
    }
    if (m_followTrain) {
        m_camera.yaw = 2.4f;
        m_camera.pitch = -0.25f;
        return;
    }
    if (name.starts_with("at:")) {
        double v[5] = {0.0, 50.0, 0.0, 0.0, -0.5};
        int n = 0;
        for (std::size_t pos = 3; pos <= name.size() && n < 5; ++n) {
            const std::size_t comma = std::min(name.find(',', pos), name.size());
            v[n] = std::strtod(name.substr(pos, comma - pos).c_str(), nullptr);
            pos = comma + 1;
        }
        m_followTrain = false;
        m_cabCamera = false;
        m_camera.position = {v[0], v[1], v[2]};
        m_camera.yaw = static_cast<float>(v[3]);
        m_camera.pitch = static_cast<float>(v[4]);
        return;
    }
    if (name == "ladder") {
        m_camera.position = {150.0, 70.0, 1010.0};
        m_camera.yaw = 0.f;
        m_camera.pitch = -1.55f;
    } else if (name == "plan") {
        m_camera.position = {250.0, 500.0, 1010.0}; // 2D plan view of Będzin Łagisza, dimensions on
        m_camera.yaw = 0.f;
        m_planHeight = 260.0;
        setPlanView(true);
        m_showDimensions = true;
        return;
    } else if (name == "station") {
        m_camera.position = {250.0, 750.0, 1010.0}; // above Będzin Łagisza, looking down
        m_camera.yaw = 0.f;
        m_camera.pitch = -1.55f;
    } else {
        m_camera.position = {300.0, 90.0, 300.0};
        m_camera.yaw = 0.785f;
        m_camera.pitch = -0.21f;
    }
}

void App::selectSky(int index) {
    if (index < 0 || index >= static_cast<int>(m_skies.size())) {
        m_sky = -1;
        m_renderer->setSky({}, {0.62f, 0.66f, 0.66f}, {0.20f, 0.38f, 0.66f});
        m_renderer->setSunDirection({0.4f, 0.8f, 0.3f});
        return;
    }
    const auto i = static_cast<std::size_t>(index);
    if (applySky(*m_renderer, m_skies[i], m_skyTextures[i], m_options.skyTurn)) m_sky = index;
}

void App::saveScreenshot(te::u32 width, te::u32 height) {
    const std::vector<te::u8> pixels = m_device->readBackbuffer(width, height);
    const int ok = stbi_write_png(m_options.screenshotPath.c_str(), static_cast<int>(width), static_cast<int>(height),
                                  4, pixels.data(), static_cast<int>(width * 4));
    TE_LOG_INFO("app", "Screenshot {} -> {}", ok ? "saved" : "FAILED", m_options.screenshotPath);
}


// Camera keys: Catmull-Rom through the positions, smoothstep between angles; time = seconds of the recording.
void App::applyCameraPath() {
    if (m_cameraPath.empty()) return;
    const int warmup = static_cast<int>(m_options.recordDelay * 30.0);
    const double t = std::max(0, m_recordFrame - warmup) / 30.0;
    const auto& k = m_cameraPath;
    std::size_t i = 0;
    while (i + 1 < k.size() && k[i + 1].t <= t) ++i;
    m_followTrain = false;
    m_cabCamera = false;
    if (i + 1 >= k.size()) {
        m_camera.position = k.back().pos;
        m_camera.yaw = static_cast<float>(k.back().yaw);
        m_camera.pitch = static_cast<float>(k.back().pitch);
        return;
    }
    const double span = std::max(1e-6, k[i + 1].t - k[i].t);
    const double u = std::clamp((t - k[i].t) / span, 0.0, 1.0);
    const glm::dvec3 p0 = k[i > 0 ? i - 1 : i].pos, p1 = k[i].pos, p2 = k[i + 1].pos, p3 = k[i + 2 < k.size() ? i + 2 : i + 1].pos;
    const double u2 = u * u, u3 = u2 * u;
    m_camera.position = 0.5 * ((2.0 * p1) + (-p0 + p2) * u + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u2 + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * u3);
    auto spline = [&](double a0, double a1, double a2, double a3) {
        return 0.5 * ((2.0 * a1) + (-a0 + a2) * u + (2.0 * a0 - 5.0 * a1 + 4.0 * a2 - a3) * u2 + (-a0 + 3.0 * a1 - 3.0 * a2 + a3) * u3);
    };
    const std::size_t i0 = i > 0 ? i - 1 : i, i3 = i + 2 < k.size() ? i + 2 : i + 1;
    m_camera.yaw = static_cast<float>(spline(k[i0].yaw, k[i].yaw, k[i + 1].yaw, k[i3].yaw));
    m_camera.pitch = static_cast<float>(spline(k[i0].pitch, k[i].pitch, k[i + 1].pitch, k[i3].pitch));
}

void App::recordFrame(te::u32 width, te::u32 height) {
    if (m_options.recordDir.empty()) return;
    const int warmup = static_cast<int>(m_options.recordDelay * 30.0);
    ++m_recordFrame;
    if (m_recordFrame % 30 == 0 && m_sim.hasVehicle()) {
        const auto& front = m_sim.train().vehicles.front();
        const glm::dvec3 p = m_sim.track().worldPosition(front.pos);
        TE_LOG_INFO("rec", "t {:.1f} front {:.1f} {:.1f} {:.1f} speed {:.1f} km/h", (m_recordFrame - warmup) / 30.0, p.x, p.y, p.z,
                    std::abs(front.v) * 3.6);
    }
    if (m_recordFrame <= warmup) return;
    const int index = m_recordFrame - warmup - 1;
    if (index == 0) std::filesystem::create_directories(m_options.recordDir);
    const std::vector<te::u8> pixels = m_device->readBackbuffer(width, height);
    const std::string path = std::format("{}/f_{:05}.png", m_options.recordDir, index);
    stbi_write_png(path.c_str(), static_cast<int>(width), static_cast<int>(height), 4, pixels.data(), static_cast<int>(width * 4));
    if (index + 1 >= static_cast<int>(m_options.recordSeconds * 30.0)) {
        TE_LOG_INFO("app", "recorded {} frames -> {}", index + 1, m_options.recordDir);
        m_window->requestClose();
    }
}

void App::buildTestScene() {
    m_box = m_renderer->createMesh(te::render::makeBox(), "box");
}

void App::handleInput() {
    const auto& in = m_window->input();
    if (m_sim.hasVehicle()) {
        // Held controls also from the F3 panel buttons and the cab (ImGui holds the keyboard while a button is pressed).
        const bool keys = !m_ui->wantsKeyboard();
        const te::TickIndex next = m_sim.currentTick() + 1;
        const te::dyn::TrainControls& c = m_sim.train().controls;
        const bool low = (keys && m_actions.isDown(Action::Horn, in)) || m_panelHorn || m_cabHold == te::assets::kCtlHorn;
        bool deviceHigh = false;
        if (const te::dyn::TrainVehicle* hv = m_sim.cabVehicleState()) {
            for (const te::dyn::DeviceDef& dev : hv->def.devices) {
                if (dev.type == "hornhigh" && dev.controlIndex >= 0 && hv->cabExtra[static_cast<std::size_t>(dev.controlIndex)] > 0.5f) deviceHigh = true;
            }
        }
        const bool high = (keys && m_actions.isDown(Action::HornHigh, in)) || m_panelHornHigh || m_cabHornHigh || deviceHigh;
        const auto tones = static_cast<te::u8>((low ? 1 : 0) | (high ? 2 : 0));
        if (tones != m_sim.hornTones()) m_commands.push(next, 0, SetHornCommand{tones});
        if (const bool held = (keys && m_actions.isDown(Action::Releaser, in)) || m_panelReleaser || m_cabHold == te::assets::kCtlReleaser;
            held != c.air.releaser) {
            m_commands.push(next, 0, SetReleaserCommand{held});
        }
        if (const bool held = (keys && m_actions.isDown(Action::Sand, in)) || m_panelSand || m_cabHold == te::assets::kCtlSand; held != c.sand) {
            m_commands.push(next, 0, SetSandCommand{held});
        }
    }
    if (m_ui->wantsKeyboard() || !m_sim.hasVehicle()) {
        return;
    }
    // Simulation actions become commands applied at the next tick.
    const te::TickIndex nextTick = m_sim.currentTick() + 1;
    const DemoState& st = m_sim.state();
    const te::dyn::TrainControls& ctl = m_sim.train().controls;
    if (m_actions.wasPressed(Action::ThrottleUp, in)) {
        m_commands.push(nextTick, 0, SetThrottleCommand{static_cast<te::i8>(ctl.notch + 1)});
    }
    if (m_actions.wasPressed(Action::ThrottleDown, in)) {
        m_commands.push(nextTick, 0, SetThrottleCommand{static_cast<te::i8>(ctl.notch - 1)});
    }
    // Driver's brake valve: Right = towards braking, Left = towards release (handle notches).
    const auto notches = valveNotches(cabValve(m_sim.train()));
    if (!notches.empty()) {
        const int cur = currentNotch(notches, ctl.air);
        int next = cur;
        if (m_actions.wasPressed(Action::BrakeMore, in)) next = std::min(cur + 1, static_cast<int>(notches.size()) - 1);
        if (m_actions.wasPressed(Action::BrakeLess, in)) next = std::max(cur - 1, 0);
        if (m_actions.wasPressed(Action::BrakeRunning, in)) {
            for (int i = 0; i < static_cast<int>(notches.size()); ++i) {
                if (notches[i].position == te::dyn::ValvePosition::Running) next = i;
            }
        }
        if (m_actions.wasPressed(Action::EmergencyBrake, in)) {
            next = static_cast<int>(notches.size()) - 1;
            m_commands.push(nextTick, 0, SetThrottleCommand{0});
        }
        if (next != cur || m_actions.wasPressed(Action::EmergencyBrake, in)) {
            m_commands.push(nextTick, 0,
                            SetBrakeValveCommand{static_cast<te::u8>(notches[next].position),
                                                 static_cast<te::u8>(std::lround(notches[next].service * 100.0))});
        }
    }
    const int indep = static_cast<int>(std::lround(ctl.air.independent * 100.0));
    if (m_actions.wasPressed(Action::IndependentMore, in)) {
        m_commands.push(nextTick, 0, SetIndependentBrakeCommand{static_cast<te::u8>(std::min(indep + 25, 100))});
    }
    if (m_actions.wasPressed(Action::IndependentLess, in)) {
        m_commands.push(nextTick, 0, SetIndependentBrakeCommand{static_cast<te::u8>(std::max(indep - 25, 0))});
    }
    handleCabMouse(nextTick);
    if (m_actions.wasPressed(Action::ToggleLights, in)) {
        const te::u16 m = m_sim.lightMask();
        m_commands.push(nextTick, 0, SetLightsCommand{m == kLightsOff ? kLightsDrive : m == kLightsDrive ? kLightsAllWhite : kLightsOff});
    }
    if (m_actions.wasPressed(Action::ReverserForward, in) && ctl.reverser < 1) {
        m_commands.push(nextTick, 0, SetReverserCommand{static_cast<te::i8>(ctl.reverser + 1)});
    }
    if (m_actions.wasPressed(Action::ReverserBackward, in) && ctl.reverser > -1) {
        m_commands.push(nextTick, 0, SetReverserCommand{static_cast<te::i8>(ctl.reverser - 1)});
    }
    if (m_actions.wasPressed(Action::TogglePause, in)) {
        m_commands.push(nextTick, 0, SetPausedCommand{!st.paused});
    }
    if (m_actions.wasPressed(Action::ToggleSwitchAhead, in) && m_sim.hasVehicle()) {
        // Switch ahead in the direction of travel (reverser), from the front or rear vehicle.
        // Travel direction relative to the train front: reverser as seen from the driven loco.
        const auto& veh = m_sim.train().vehicles;
        const te::dyn::TrainVehicle* cab = m_sim.trains().findVehicle(m_sim.cabVehicle());
        const bool backwards = (ctl.reverser < 0) != (cab && cab->reversed);
        te::rail::TrackPosition from = backwards ? veh.back().pos : veh.front().pos;
        if (backwards) from.direction = static_cast<te::i8>(-from.direction);
        if (const auto ahead = m_sim.track().nodeAhead(from, 200.0, true)) {
            toggleSwitch(ahead->node);
        }
    }
    if (m_actions.wasPressed(Action::ToggleEditor, in)) {
        setEditorActive(!m_editorActive);
    }
    if (m_actions.wasPressed(Action::ToggleFollowCamera, in)) {
        if (m_depot) setCameraPreset(m_cabCamera ? "train" : "cab");
        else setCameraPreset(!m_followTrain ? "train" : m_cabCamera ? "origin" : "cab");
    }
    if (m_actions.wasPressed(Action::ToggleMinimap, in)) m_mapMode = (m_mapMode + 2) % 3;
    if (m_actions.wasPressed(Action::ToggleTrackLabels, in)) m_showTrackLabels = !m_showTrackLabels;
    if (in.wasPressed(Key::Space) && m_sim.hasVehicle() && !m_editorActive) {
        m_commands.push(m_sim.currentTick() + 1, 0, VigilanceCommand{m_sim.cabVehicle()});
    }
    // Local actions.
    if (m_actions.wasPressed(Action::ToggleVsync, in)) {
        m_window->setVsync(!m_window->vsync());
    }
    if (m_actions.wasPressed(Action::ToggleDebugPanel, in)) {
        m_showDebugPanel = !m_showDebugPanel;
        m_debugPanelSaved = m_showDebugPanel;
        m_settingsSaveAt = te::nowSeconds() + 1.0;
    }
    if (!m_editorActive && in.wasPressed(Key::F2)) m_showDashboard = !m_showDashboard;
    if (!m_editorActive && in.wasPressed(Key::F3)) m_showCabPanel = !m_showCabPanel;
    if (in.wasPressed(Key::F10)) m_bareMode = !m_bareMode; // no ImGui windows at all (max FPS check)
    if (m_editorActive) {
        handleEditorInput();
    } else if (m_actions.wasPressed(Action::Quit, in)) {
        if (m_editorEmbedded) leaveEditorMode();
        else if (m_options.editorApp) m_window->requestClose();
        else if (!m_menu.settingsOpen()) setPauseMenu(!m_pauseMenu);
    }
}

void App::setPauseMenu(bool open) {
    if (open == m_pauseMenu) return;
    m_pauseMenu = open;
    m_menu.closeSettings();
    const te::TickIndex next = m_sim.currentTick() + 1;
    if (open) {
        m_pausedBeforeMenu = m_sim.state().paused;
        m_commands.push(next, 0, SetPausedCommand{true});
        m_window->setCursorCaptured(false);
    } else {
        m_commands.push(next, 0, SetPausedCommand{m_pausedBeforeMenu});
    }
}

SettingsState App::settingsState() const {
    SettingsState s;
    s.vsync = m_window->vsync();
    s.fullscreen = m_window->fullscreen();
    s.fpsLimit = m_fpsLimit;
    s.volume = m_volume;
    s.ambientVolume = m_ambientVolume;
    s.trainVolume = m_trainVolume;
    s.quality = static_cast<int>(m_renderer->quality().preset);
    s.look = m_renderer->look();
    s.smoke = m_smokeSettings;
    for (const auto& sky : m_skies) s.skies.push_back(sky.name);
    s.sky = m_sky;
    s.skyTurn = m_options.skyTurn;
    s.treeDistance = m_treeDistance;
    return s;
}

void App::applySettingsState(const SettingsState& s) {
    if (s.vsync != m_window->vsync()) m_window->setVsync(s.vsync);
    if (s.fullscreen != m_window->fullscreen()) m_window->setFullscreen(s.fullscreen);
    m_fpsLimit = std::clamp(s.fpsLimit, 0, 1000);
    m_volume = std::clamp(s.volume, 0.f, 1.f);
    m_ambientVolume = std::clamp(s.ambientVolume, 0.f, 1.f);
    m_trainVolume = std::clamp(s.trainVolume, 0.f, 1.f);
    if (m_audio) m_audio->setMasterVolume(0.45f * m_volume);
    m_ambientSound.setGain(m_ambientVolume);
    m_locoSound.setGain(m_trainVolume);
    if (s.quality != static_cast<int>(m_renderer->quality().preset)) {
        m_renderer->setQuality(te::render::QualitySettings::forPreset(static_cast<te::render::QualityPreset>(std::clamp(s.quality, 0, 3))));
    }
    m_renderer->setLook(s.look);
    m_smokeSettings = s.smoke;
    if (std::abs(s.treeDistance - m_treeDistance) > 1.f) {
        m_treeDistance = std::clamp(s.treeDistance, 300.f, 4000.f);
        m_treeDistanceAt = te::nowSeconds();
    }
    if (s.sky != m_sky || s.skyTurn != m_options.skyTurn) {
        m_options.skyTurn = s.skyTurn;
        selectSky(s.sky);
    }
    m_settingsSaveAt = te::nowSeconds() + 1.0;
}

std::vector<std::pair<std::filesystem::path, std::string>> App::listSaves() const {
    if (m_saveListAt >= 0.0 && te::nowSeconds() - m_saveListAt < 1.0) return m_saveList;
    std::vector<std::pair<std::filesystem::path, std::string>> out;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(m_assetsDir / "mods" / "saves", ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".scn") continue;
        const auto sc = te::world::loadScenarioFile(e.path());
        if (!sc) continue;
        const std::string title = sc.value().world.empty() ? stationTitle(sc.value().station) : worldTitle(sc.value().world);
        const std::string stem = e.path().stem().string();
        std::string when = stem;
        if (stem.size() >= 15) when = std::format("{}.{}.{} {}:{}", stem.substr(8, 2), stem.substr(5, 2), stem.substr(0, 4), stem.substr(11, 2), stem.substr(13, 2));
        out.emplace_back(e.path(), title + "  ·  " + when);
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first.stem().string() > b.first.stem().string(); });
    m_saveList = out;
    m_saveListAt = te::nowSeconds();
    return out;
}

void App::saveGame() {
    te::world::Scenario sc;
    if (!m_worldStem.empty()) sc.world = m_worldStem;
    else if (!m_stationPath.empty() && !m_depot) sc.station = m_stationPath.stem().string();
    if (sc.world.empty() && sc.station.empty()) {
        ui::toast("Tu nie da się zapisać gry.", true);
        return;
    }
    const te::rail::TrackNetwork& track = m_sim.track();
    for (te::rail::NodeId id = 0; id < track.nodes().size(); ++id) {
        if (track.node(id).kind == te::rail::NodeKind::Switch) sc.switches.push_back({id, track.node(id).state == te::rail::SwitchState::Diverging});
    }
    for (const te::dyn::Train& t : m_sim.trains().trains()) {
        if (t.vehicles.empty()) continue;
        te::world::ScenarioConsist c;
        c.front = t.vehicles.front().pos;
        for (const te::dyn::TrainVehicle& v : t.vehicles) {
            std::string stem;
            for (const auto& [id, def] : m_sim.vehicles()) {
                if (def.name == v.def.name) stem = id;
            }
            if (stem.empty()) continue;
            c.vehicles.push_back(stem);
            c.skins.push_back(m_sim.skin(v.id));
            c.handbrake = c.handbrake || v.handbrakeOn;
            c.player = c.player || v.id == m_sim.cabVehicle();
        }
        if (!c.vehicles.empty()) sc.consists.push_back(std::move(c));
    }
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H%M%S", &local);
    const std::filesystem::path path = m_assetsDir / "mods" / "saves" / (std::string(stamp) + ".scn");
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (const auto r = te::world::saveScenarioFile(path, sc); !r) {
        ui::toast(r.error().message, true);
        return;
    }
    m_saveListAt = -1.0;
    ui::toast("Gra zapisana.");
}

std::string App::worldTitle(const std::string& stem) const {
    for (const StationEntry& w : m_worlds) {
        if (w.first == stem) return w.second;
    }
    return stem;
}

std::string App::stationTitle(const std::string& stem) const {
    for (const StationEntry& s : m_stations) {
        if (s.first == stem) return s.second;
    }
    return stem;
}

MenuInfo App::menuInfo() const {
    MenuInfo info;
    for (const auto& save : listSaves()) info.saves.push_back(save.second);
    const auto last = te::world::loadScenarioFile(lastScenarioPath(m_assetsDir));
    if (!last) return info;
    const te::world::Scenario& sc = last.value();
    std::string station = sc.world.empty() ? sc.station : sc.world;
    for (const StationEntry& s : sc.world.empty() ? m_stations : m_worlds) {
        if (s.first == station) station = s.second;
    }
    std::string consist;
    for (const te::world::ScenarioConsist& c : sc.consists) {
        if (!c.player || c.vehicles.empty()) continue;
        std::map<std::string, int> count;
        std::vector<std::string> order;
        for (const std::string& v : c.vehicles) {
            if (count[v]++ == 0) order.push_back(v);
        }
        for (const std::string& v : order) {
            if (!consist.empty()) consist += " + ";
            consist += count[v] > 1 ? std::format("{} × {}", count[v], v) : v;
        }
    }
    info.canPlay = (sc.world.empty() ? m_stationFiles.contains(sc.station) : m_worldFiles.contains(sc.world)) && !consist.empty();
    if (info.canPlay) info.lastJourney = station + ", " + consist;
    return info;
}

// Main menu: the last station seen from an orbiting camera behind the panel.
void App::drawMenuScreen(double frameSeconds) {
    if (m_menuBackground == 1) {
        if (const auto last = te::world::loadScenarioFile(lastScenarioPath(m_assetsDir)); last && m_stationFiles.contains(last.value().station)) {
            buildStation(last.value().station);
        } else if (!m_stations.empty()) {
            buildStation(m_stations.front().first);
        }
        glm::dvec3 lo(1e18), hi(-1e18);
        for (const auto& seg : m_sim.track().segments()) {
            for (int i = 0; i <= 4; ++i) {
                const glm::dvec3 p = seg.curve.position(seg.curve.length() * i / 4.0);
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
        }
        if (lo.x < hi.x) {
            m_orbitCenter = (lo + hi) * 0.5;
            m_orbitRadius = std::clamp(glm::length(glm::dvec2(hi.x - lo.x, hi.z - lo.z)) * 0.12, 120.0, 300.0);
        }
        const auto& segs = m_sim.track().segments();
        if (m_stationStart.segment < segs.size()) {
            const auto& c = segs[m_stationStart.segment].curve;
            m_orbitCenter = c.position(std::clamp(m_stationStart.s, 0.0, c.length()));
        }
        m_menuBackground = 2;
    } else if (m_menuBackground == 0) {
        m_menuBackground = 1;
    }
    syncWorldVisuals();
    m_orbitAngle += std::min(frameSeconds, 0.1) * 0.025;
    const glm::dvec3 eye = m_orbitCenter + glm::dvec3(std::cos(m_orbitAngle) * m_orbitRadius, m_orbitRadius * 0.42,
                                                      std::sin(m_orbitAngle) * m_orbitRadius);
    const glm::dvec3 d = m_orbitCenter - eye;
    m_camera.position = eye;
    m_camera.yaw = static_cast<float>(std::atan2(-d.x, -d.z));
    m_camera.pitch = static_cast<float>(std::atan2(d.y, glm::length(glm::dvec2(d.x, d.z))));
    m_followTrain = false;
    m_cabCamera = false;
}

// Esc in the game / "Wroc do menu": back to the launcher, the session's sounds and smoke stopped.
void App::returnToLauncher() {
    m_depot = false;
    m_sim.setViewOnly(false);
    if (m_audio) {
        m_locoSound.clear(*m_audio);
        m_ambientSound.stop(*m_audio);
    }
    m_smoke.clear();
    m_smokeEmit.clear();
    m_smokeBodyPrev.clear();
    m_window->setCursorCaptured(false);
    m_launcherActive = true;
    m_advancedLauncher = false;
    m_menuBackground = 2;
    initLauncher();
}

void App::setEditorActive(bool active) {
    if (active && m_streamer.active()) {
        if (!m_worldStem.empty()) {
            ui::toast("Edytor działa na pojedynczej stacji.", true);
            return;
        }
        materializeStreamed();
    }
    m_editorActive = active;
    m_editor.cancelChain();
    if (active && m_followTrain) {
        setCameraPreset("origin");
    }
}

void App::handleEditorInput() {
    const auto& in = m_window->input();
    const te::TickIndex nextTick = m_sim.currentTick() + 1;
    if (in.wasPressed(Key::D1)) m_editor.setTool(EditorTool::Lay);
    if (in.wasPressed(Key::D2)) m_editor.setTool(EditorTool::Switch);
    if (in.wasPressed(Key::D3)) m_editor.setTool(EditorTool::Delete);
    if (in.wasPressed(Key::D4)) m_editor.setTool(EditorTool::Profile);
    if (in.wasPressed(Key::D5)) m_editor.setTool(EditorTool::Platform);
    if (in.wasPressed(Key::D6)) m_editor.setTool(EditorTool::Parallel);
    if (in.wasPressed(Key::D7)) m_editor.setTool(EditorTool::Select);
    if (in.wasPressed(Key::D8)) m_editor.setTool(EditorTool::Numbers);
    if (in.wasPressed(Key::D9)) m_editor.setTool(EditorTool::Handles);
    if (in.wasPressed(Key::D0)) m_editor.setTool(EditorTool::Props);
    if (in.wasPressed(Key::Minus)) m_editor.setTool(EditorTool::Zones);
    if (in.wasPressed(Key::Equal)) m_editor.setTool(EditorTool::Fences);
    if (in.wasPressed(Key::Backslash)) m_editor.setTool(EditorTool::Ruler);
    if (in.wasPressed(Key::Apostrophe)) m_editor.setTool(EditorTool::Objects);
    if (in.wasPressed(Key::Semicolon)) m_editor.setTool(EditorTool::Connectors);
    if (in.wasPressed(Key::Slash)) m_editor.setTool(EditorTool::Paint);
    if (in.wasPressed(Key::F2)) setPlanView(!m_planView);
    if (in.wasPressed(Key::R)) m_editor.toggleReverse();
    if (in.wasPressed(Key::G)) m_editor.togglePrecise();
    if (in.wasPressed(Key::Escape)) m_editor.cancelChain();
    const bool ctrl = in.isDown(Key::LeftControl) || in.isDown(Key::RightControl);
    if (ctrl && in.wasPressed(Key::Z)) m_commands.push(nextTick, 0, EditUndoCommand{});
    if (ctrl && in.wasPressed(Key::Y)) m_commands.push(nextTick, 0, EditRedoCommand{});
}

std::filesystem::path App::resolveMapPath(const std::string& path) const {
    const std::filesystem::path p(path);
    return p.is_absolute() ? p : m_assetsDir / p;
}

bool App::loadMap(const std::filesystem::path& path) {
    if (insideUiFrame()) {
        m_deferredLoad = [this, path] { loadMap(path); };
        return true;
    }
    showLoadingScreen(path.stem().string());
    auto tile = te::world::loadTile(path);
    if (!tile) {
        m_mapMessage = tile.error().message;
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return false;
    }
    if (const auto bad = te::rail::firstUnsupportedGauge(tile.value().track)) {
        m_mapMessage = std::format("map {}: gauge {:.0f} mm not supported (only 1435 mm)", path.string(), *bad * 1000.0);
        TE_LOG_ERROR("app", "{}", m_mapMessage);
        return false;
    }
    te::world::TileData data = std::move(tile).value();
    m_sim.resetTrack(std::move(data.track), {}, std::move(data.platforms));
    m_sim.resetProps({});
    m_sim.resetZones({});
    m_sim.resetFences({});
    m_stationPath.clear();
    setScenery({}, {});
    m_mapMessage = "Loaded " + path.string();
    TE_LOG_INFO("app", "{}", m_mapMessage);
    return true;
}

void App::saveMap(const std::filesystem::path& path) {
    const auto saved = te::world::saveTile(path, te::world::TileData{m_sim.track(), m_sim.platforms()});
    m_mapMessage = saved ? "Saved " + path.string() : saved.error().message;
    TE_LOG_INFO("app", "{}", m_mapMessage);
}

void App::toggleSwitch(te::rail::NodeId node) {
    const auto current = m_sim.track().node(node).state;
    const auto next = current == te::rail::SwitchState::Straight ? te::rail::SwitchState::Diverging
                                                                  : te::rail::SwitchState::Straight;
    m_commands.push(m_sim.currentTick() + 1, 0, SetSwitchCommand{node, static_cast<te::u8>(next)});
}

void App::setPlanView(bool on) {
    m_planView = on;
    if (on) {
        const glm::dvec3 keep = m_camera.position;
        if (m_followTrain) setCameraPreset("origin");
        m_camera.position = keep;
        m_camera.orthoHeight = static_cast<float>(m_planHeight);
        m_camera.pitch = -std::numbers::pi_v<float> / 2.f;
        m_camera.position.y = 500.0;
    } else {
        m_camera.orthoHeight = 0.f;
        m_camera.pitch = -0.6f;
        m_camera.position.y = 60.0;
    }
}

void App::updateCamera(double frameSeconds) {
    m_frameSeconds = frameSeconds;
    const auto& in = m_window->input();
    if (m_planView) {
        // 2D plan view: WASD pans, wheel zooms, Q/E turn the map.
        if (!m_ui->wantsMouse() && in.scrollY() != 0.0) {
            m_planHeight = std::clamp(m_planHeight * std::pow(0.85, in.scrollY()), 20.0, 8000.0);
            m_camera.orthoHeight = static_cast<float>(m_planHeight);
        }
        if (m_ui->wantsKeyboard()) return;
        const glm::dvec3 north(-std::sin(m_camera.yaw), 0.0, -std::cos(m_camera.yaw));
        const glm::dvec3 east(m_camera.right());
        glm::dvec3 move(0.0);
        if (m_actions.isDown(Action::MoveForward, in)) move += north;
        if (m_actions.isDown(Action::MoveBack, in)) move -= north;
        if (m_actions.isDown(Action::MoveRight, in)) move += east;
        if (m_actions.isDown(Action::MoveLeft, in)) move -= east;
        if (m_actions.isDown(Action::MoveUp, in)) m_camera.yaw -= static_cast<float>(frameSeconds);
        if (m_actions.isDown(Action::MoveDown, in)) m_camera.yaw += static_cast<float>(frameSeconds);
        const double speed = m_planHeight * 0.8 * (m_actions.isDown(Action::MoveFast, in) ? 3.0 : 1.0);
        if (glm::dot(move, move) > 0.0) m_camera.position += glm::normalize(move) * speed * frameSeconds;
        return;
    }
    const bool hornHover = m_cabCamera && m_cabModel && m_cabHover >= 0 &&
                           m_cabModel->parts[static_cast<std::size_t>(m_cabHover)].control == te::assets::kCtlHorn;
    const bool look = in.isDown(MouseButton::Right) && !m_ui->wantsMouse() && !m_cabHornHigh && !(hornHover && !m_window->cursorCaptured());
    m_window->setCursorCaptured(look || (m_window->cursorCaptured() && in.isDown(MouseButton::Right)));
    if (m_window->cursorCaptured()) {
        constexpr float kSensitivity = 0.0025f;
        m_camera.yaw -= static_cast<float>(in.mouseDeltaX()) * kSensitivity;
        m_camera.pitch -= static_cast<float>(in.mouseDeltaY()) * kSensitivity;
        m_camera.pitch = std::clamp(m_camera.pitch, -1.55f, 1.55f);
    }
    if (m_followTrain) {
        if (!m_ui->wantsMouse() && in.scrollY() != 0.0) {
            m_followDistance = std::clamp(m_followDistance * std::pow(0.85, in.scrollY()), 4.0, 300.0);
        }
        return; // position is set in submitScene from the interpolated train pose
    }
    if (!m_ui->wantsMouse() && in.scrollY() != 0.0 && !m_cabCamera) {
        m_cameraSpeed = std::clamp(m_cameraSpeed * std::pow(1.25f, static_cast<float>(in.scrollY())), 1.f, 2000.f);
    }
    if (m_ui->wantsKeyboard()) {
        return;
    }
    glm::vec3 move(0.f);
    if (m_actions.isDown(Action::MoveForward, in)) move += m_camera.forward();
    if (m_actions.isDown(Action::MoveBack, in)) move -= m_camera.forward();
    if (m_actions.isDown(Action::MoveRight, in)) move += m_camera.right();
    if (m_actions.isDown(Action::MoveLeft, in)) move -= m_camera.right();
    if (m_actions.isDown(Action::MoveUp, in)) move.y += 1.f;
    if (m_actions.isDown(Action::MoveDown, in)) move.y -= 1.f;
    if (glm::dot(move, move) > 0.f) {
        const float speed = m_cameraSpeed * (m_actions.isDown(Action::MoveFast, in) ? 5.f : 1.f);
        m_camera.position += glm::dvec3(glm::normalize(move)) * (static_cast<double>(speed) * frameSeconds);
    }
}

// Mouse in the cab view: wheel over a lever moves it a notch, click toggles a switch, holding a button presses it.
void App::handleCabMouse(te::TickIndex next) {
    using namespace te::assets;
    const auto& in = m_window->input();
    const te::dyn::TrainVehicle* cab = m_sim.hasVehicle() ? m_sim.cabVehicleState() : nullptr;
    auto release = [&] {
        if (m_cabHold == kCtlStarter && cab) m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Starter, false});
        if (m_cabHold == kCtlStop && cab) m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Stop, false});
        if (m_cabHold >= kCtlGeneric && m_cabHold < kCtlCount && cab) {
            m_commands.push(next, 0, CabControlCommand{cab->id, static_cast<te::u8>(m_cabHold - kCtlGeneric), 0.f});
        }
        m_cabHold = 0;
    };
    if (m_cabHold != 0 && !in.isDown(te::platform::MouseButton::Left)) release();
    if (m_cabHornHigh && !in.isDown(te::platform::MouseButton::Right)) m_cabHornHigh = false;
    m_cabHover = -1;
    if (!m_cabCamera || !m_cabModel || !cab || m_ui->wantsMouse() || m_window->cursorCaptured()) return;
    const auto ws = m_window->windowSize();
    if (ws.width == 0 || ws.height == 0) return;
    const glm::dquat inv = glm::inverse(glm::dquat(m_cabRotation));
    const glm::dvec3 o = inv * (m_camera.screenRayOrigin(in.mouseX(), in.mouseY(), ws.width, ws.height) - m_cabPosition);
    const glm::dvec3 d = inv * m_camera.screenRay(in.mouseX(), in.mouseY(), ws.width, ws.height);
    double best = 1e9;
    for (std::size_t i = 0; i < m_cabModel->parts.size(); ++i) {
        const te::render::VehicleModel::Part& p = m_cabModel->parts[i];
        if (p.group != 2 || p.control == 0 || p.motion == kMotionVisible || p.control == kCtlWheel) continue;
        if (p.control >= kCtlSpeed && p.control <= kCtlOilPressure) continue;
        if (p.control >= kCtlGeneric) {
            const std::size_t gi = static_cast<std::size_t>(p.control - kCtlGeneric);
            const std::uint8_t kind = gi < m_cabModel->cabKinds.size() ? m_cabModel->cabKinds[gi] : kCabSwitch;
            if (kind == kCabGauge || kind == kCabLamp) continue;
        }
        double t0 = 0.0, t1 = 1e9;
        bool hit = true;
        for (int a = 0; a < 3 && hit; ++a) {
            const double lo = p.boundsMin[a] - 0.01, hi = p.boundsMax[a] + 0.01;
            if (std::abs(d[a]) < 1e-12) {
                hit = o[a] >= lo && o[a] <= hi;
                continue;
            }
            double ta = (lo - o[a]) / d[a], tb = (hi - o[a]) / d[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            hit = t0 <= t1;
        }
        if (hit && t0 < best && t0 < 3.0) {
            best = t0;
            m_cabHover = static_cast<int>(i);
        }
    }
    if (m_cabHover < 0) return;
    const te::render::VehicleModel::Part& part = m_cabModel->parts[static_cast<std::size_t>(m_cabHover)];
    const te::dyn::TrainControls& c = m_sim.train().controls;
    const int wheel = in.scrollY() > 0.0 ? 1 : in.scrollY() < 0.0 ? -1 : 0;
    const bool click = in.wasPressed(te::platform::MouseButton::Left);
    const te::u8 ctl = part.control;
    if (ctl == kCtlThrottle && wheel != 0) {
        m_commands.push(next, 0, SetThrottleCommand{static_cast<te::i8>(c.notch + wheel)});
    } else if (ctl == kCtlBrakeValve && wheel != 0) {
        const auto notches = valveNotches(cabValve(m_sim.train()));
        if (!notches.empty()) {
            const int n = std::clamp(currentNotch(notches, c.air) - wheel, 0, static_cast<int>(notches.size()) - 1);
            m_commands.push(next, 0, SetBrakeValveCommand{static_cast<te::u8>(notches[static_cast<std::size_t>(n)].position),
                                                          static_cast<te::u8>(std::lround(notches[static_cast<std::size_t>(n)].service * 100.0))});
        }
    } else if (ctl == kCtlIndependent && wheel != 0) {
        const int v = std::clamp(static_cast<int>(std::lround(c.air.independent * 100.0)) - wheel * 20, 0, 100);
        m_commands.push(next, 0, SetIndependentBrakeCommand{static_cast<te::u8>(v)});
    } else if (ctl == kCtlReverser && (wheel != 0 || click)) {
        const int r = wheel != 0 ? std::clamp(c.reverser + wheel, -1, 1) : (c.reverser >= 1 ? -1 : c.reverser + 1);
        m_commands.push(next, 0, SetReverserCommand{static_cast<te::i8>(r)});
    } else if (ctl >= kCtlGeneric && ctl < kCtlCount) {
        const std::size_t gi = static_cast<std::size_t>(ctl - kCtlGeneric);
        const std::uint8_t kind = gi < m_cabModel->cabKinds.size() ? m_cabModel->cabKinds[gi] : kCabSwitch;
        if (click && (kind == kCabSwitch || kind == kCabLever)) {
            m_commands.push(next, 0, CabControlCommand{cab->id, static_cast<te::u8>(gi), cab->cabExtra[gi] > 0.5f ? 0.f : 1.f});
        } else if (click && kind == kCabButton) {
            m_commands.push(next, 0, CabControlCommand{cab->id, static_cast<te::u8>(gi), 1.f});
            m_cabHold = ctl;
        } else if (kind == kCabSelector || kind == kCabKnob) {
            const int dir = wheel != 0 ? wheel : click ? 1 : in.wasPressed(te::platform::MouseButton::Right) ? -1 : 0;
            if (dir != 0) {
                const bool stepped = kind == kCabSelector;
                const float v = std::clamp(cab->cabExtra[gi] + static_cast<float>(dir) * (stepped ? 1.f : 0.1f), stepped ? 1.f : 0.f, stepped ? 10.f : 1.f);
                m_commands.push(next, 0, CabControlCommand{cab->id, static_cast<te::u8>(gi), v});
            }
        }
    } else if (click) {
        if (ctl >= kCtlLamp && ctl < kCtlLamp + 12) {
            m_commands.push(next, 0, SetLightsCommand{static_cast<te::u16>(m_sim.lightMask() ^ (1u << (ctl - kCtlLamp)))});
        } else if (ctl == kCtlFuelPump) {
            m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::FuelPump, !cab->diesel.fuelPumpOn});
        } else if (ctl == kCtlBattery) {
            m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Battery, !cab->diesel.batteryOn});
        } else if (ctl == kCtlSand) {
            m_cabHold = ctl;
        } else if (ctl == kCtlOilPump) {
            m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::OilPump, !cab->diesel.oilPumpOn});
        } else if (ctl == kCtlInstrumentLight) {
            m_commands.push(next, 0, SetCabLightsCommand{!m_sim.instrumentLight(), m_sim.cabLight()});
        } else if (ctl == kCtlCabLight) {
            m_commands.push(next, 0, SetCabLightsCommand{m_sim.instrumentLight(), !m_sim.cabLight()});
        } else if (ctl == kCtlStarter) {
            m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Starter, true});
            m_cabHold = ctl;
        } else if (ctl == kCtlStop) {
            m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Stop, true});
            m_cabHold = ctl;
        } else if (ctl == kCtlVigilanceReset) {
            m_commands.push(next, 0, VigilanceCommand{cab->id});
            m_cabHold = ctl;
        } else if (ctl == kCtlHorn || ctl == kCtlReleaser) {
            m_cabHold = ctl;
        }
    }
    if (ctl == kCtlHorn && in.wasPressed(te::platform::MouseButton::Right)) m_cabHornHigh = true;
}

// Engine speed as heard and shown: the governor never holds it perfectly still (presentation only).
double App::shownRpm(const te::dyn::TrainVehicle& veh) const {
    if (!veh.diesel.running) return veh.diesel.rpm;
    const double t = static_cast<double>(m_sim.currentTick()) / 60.0 + veh.id * 1.7;
    const double wobble = 0.010 * std::sin(t * 1.9) + 0.006 * std::sin(t * 5.3 + 1.0) + 0.004 * std::sin(t * 11.7 + 2.0);
    return veh.diesel.rpm * (1.0 + wobble);
}

void App::cabControlValues(const te::dyn::TrainVehicle& veh, std::array<float, te::assets::kCtlCount>& out) const {
    using namespace te::assets;
    const te::dyn::TrainControls& c = m_sim.train().controls;
    out[kCtlThrottle] = static_cast<float>(c.notch);
    float valve = 0.f;
    switch (c.air.valve) {
    case te::dyn::ValvePosition::Lap: valve = -2.f; break;
    case te::dyn::ValvePosition::Fill: valve = -1.f; break;
    case te::dyn::ValvePosition::Running: valve = 0.f; break;
    case te::dyn::ValvePosition::Service: valve = 1.f + 4.f * static_cast<float>(c.air.service); break;
    case te::dyn::ValvePosition::Emergency: valve = 6.f; break;
    }
    out[kCtlBrakeValve] = valve;
    out[kCtlIndependent] = static_cast<float>(c.air.independent);
    out[kCtlReverser] = static_cast<float>(c.reverser);
    out[kCtlSpeed] = static_cast<float>(std::abs(veh.v) * 3.6);
    out[kCtlBrakeCylinder] = static_cast<float>(veh.air.brakeCylinder() * 0.1);
    out[kCtlBrakePipe] = static_cast<float>(veh.air.pipe * 0.1);
    out[kCtlMainReservoir] = static_cast<float>(veh.air.main * 0.1);
    out[kCtlEngineRevs] = static_cast<float>(shownRpm(veh) / 60.0);
    out[kCtlOilPressure] = static_cast<float>(veh.diesel.oilPressure * 0.1);
    out[kCtlHorn] = (m_sim.hornTones() & 1) != 0 ? 1.f : (m_sim.hornTones() & 2) != 0 ? -1.f : 0.f;
    out[kCtlReleaser] = c.air.releaser ? 1.f : 0.f;
    out[kCtlFuelPump] = veh.diesel.fuelPumpOn ? 1.f : 0.f;
    out[kCtlOilPump] = veh.diesel.oilPumpOn ? 1.f : 0.f;
    out[kCtlBattery] = veh.diesel.batteryOn ? 1.f : 0.f;
    out[kCtlSand] = c.sand || m_cabHold == kCtlSand ? 1.f : 0.f;
    const bool battery = !veh.def.diesel.present || veh.diesel.batteryOn;
    out[kCtlInstrumentLight] = m_sim.instrumentLight() ? 1.f : 0.f;
    out[kCtlCabLight] = m_sim.cabLight() ? 1.f : 0.f;
    out[kCtlMotorOverload] = battery && veh.diesel.motorTripped ? 1.f : 0.f;
    out[kCtlVigilanceWarn] = battery && (veh.diesel.vigilanceWarn || veh.diesel.vigilanceTripped) ? 1.f : 0.f;
    if (!battery) out[kCtlInstrumentLight] = 0.f;
    out[kCtlStarter] = veh.diesel.starterHeld ? 1.f : 0.f;
    out[kCtlStop] = veh.diesel.stopHeld ? 1.f : 0.f;
    out[kCtlVigilanceReset] = m_cabHold == kCtlVigilanceReset ? 1.f : 0.f;
    if (m_cabHold == kCtlHorn) out[kCtlHorn] = 1.f;
    if (m_cabHornHigh) out[kCtlHorn] = -1.f;
    for (std::size_t g = 0; g < veh.cabExtra.size(); ++g) out[static_cast<std::size_t>(kCtlGeneric) + g] = veh.cabExtra[g];
    for (int b = 0; b < 12; ++b) out[static_cast<std::size_t>(kCtlLamp + b)] = (m_sim.lightMask() >> b & 1u) != 0 ? 1.f : 0.f;
}

void App::animateCabControls(te::u32 vehicle, std::array<float, te::assets::kCtlCount>& c) {
    using namespace te::assets;
    const float dt = static_cast<float>(std::min(m_frameSeconds, 0.1));
    if (vehicle != m_cabShownVehicle) {
        m_cabShownVehicle = vehicle;
        m_cabShown = c;
        m_haslerSpeed = c[kCtlSpeed];
        m_haslerClock = 0.0;
        return;
    }
    m_haslerClock += dt;
    if (m_haslerClock >= 0.25) {
        m_haslerClock = std::fmod(m_haslerClock, 0.25);
        if (c[kCtlSpeed] > 0.3f || m_haslerSpeed > 0.3f) m_haslerTick = true;
        m_haslerSpeed = c[kCtlSpeed];
    }
    c[kCtlSpeed] = m_haslerSpeed;
    for (std::size_t i = 0; i < c.size(); ++i) {
        if (i == kCtlWheel || i == kCtlMotorOverload || i == kCtlVigilanceWarn || i == kCtlCabSignal) {
            m_cabShown[i] = c[i];
            continue;
        }
        const bool gauge = i == kCtlBrakeCylinder || i == kCtlBrakePipe || i == kCtlMainReservoir || i == kCtlEngineRevs ||
                           i == kCtlOilPressure;
        const float rate = i == kCtlSpeed ? 30.f : gauge ? 5.f : 11.f;
        m_cabShown[i] += (c[i] - m_cabShown[i]) * (1.f - std::exp(-rate * dt));
        c[i] = m_cabShown[i];
    }
}

void App::updateSound() {
    if (!m_audio || !m_audio->ok()) return;
    m_ambientSound.update(*m_audio, {m_camera.position.x, m_camera.position.z}, m_cabCamera && m_followTrain, m_frameSeconds);
    const te::dyn::TrainVehicle* cab = m_sim.hasVehicle() ? m_sim.cabVehicleState() : nullptr;
    const auto model = cab ? m_modelPaths.find(cab->def.name) : m_modelPaths.end();
    const std::filesystem::path dir = model != m_modelPaths.end() ? model->second.parent_path() : std::filesystem::path{};
    if (dir != m_locoSound.modelDir()) {
        if (dir.empty()) m_locoSound.clear(*m_audio);
        else m_locoSound.load(*m_audio, dir);
    }
    if (!cab || dir.empty()) return;
    m_audio->setListener(m_camera.forward(), {0.f, 1.f, 0.f});
    LocoSoundState s;
    s.engine = cab->def.diesel.present;
    s.rpm = shownRpm(*cab);
    s.idleRpm = cab->def.diesel.idleRpm;
    s.maxRpm = cab->def.diesel.maxRpm;
    s.running = cab->diesel.running;
    s.oilPump = cab->diesel.oilPumpOn && cab->diesel.batteryOn;
    s.fuelPump = cab->diesel.fuelPumpOn && cab->diesel.batteryOn;
    s.compressor = cab->air.compressorOn;
    const auto& ctl = m_sim.train().controls;
    s.sand = ctl.sand;
    s.releaser = ctl.air.releaser;
    s.emergency = ctl.air.valve == te::dyn::ValvePosition::Emergency;
    s.pipe = cab->air.pipe;
    s.cylinder = cab->air.brakeCylinder();
    s.dt = m_frameSeconds;
    std::array<float, te::assets::kCtlCount> controls{};
    cabControlValues(*cab, controls);
    s.controls = &controls;
    s.load = cab->diesel.output * m_sim.train().controls.notch / std::max(1, m_sim.train().maxNotch());
    s.speed = std::abs(cab->v);
    s.brake = cab->brake;
    s.horn = (m_sim.hornTones() & 1) != 0;
    s.hornHigh = (m_sim.hornTones() & 2) != 0;
    s.inCab = m_cabCamera && m_followTrain;
    s.speedKmh = m_haslerSpeed;
    s.haslerTick = m_haslerTick;
    s.notch = m_sim.train().controls.notch;
    s.valve = static_cast<int>(ctl.air.valve);
    s.independent = ctl.air.independent;
    s.radioStop = cab->radioOn && cab->radioStop;
    if (m_cabModel && cab->radioOn) {
        float channel = 1.f;
        bool call = false;
        for (std::size_t gi = 0; gi < m_cabModel->cabNames.size() && gi < cab->cabExtra.size(); ++gi) {
            if (m_cabModel->cabNames[gi] == "radiochannel_sw") channel = cab->cabExtra[gi];
            else if (m_cabModel->cabNames[gi] == "radiocall3_sw") call = cab->cabExtra[gi] > 0.5f;
        }
        s.radioCall3 = call && std::lround(channel) != 10;
    }
    s.vigilanceWarn = cab->diesel.vigilanceOn && (cab->diesel.vigilanceWarn || cab->diesel.vigilanceTripped);
    m_haslerTick = false;
    if (m_cabEye) s.cabOffset = glm::vec3(*m_cabEye - m_camera.position);
    m_locoSound.update(*m_audio, s, glm::vec3(m_sim.track().worldPosition(cab->pos) - m_camera.position));
}

void App::logProfile() {
    if (m_profileTotalFrames > 120 && !m_profileLogged) {
        m_profileLogged = true;
        const double frames = static_cast<double>(std::max<long long>(1, m_profileTotalFrames - 120));
        TE_LOG_INFO("perf", "Pomiar: srednio z {} klatek [ms]", m_profileTotalFrames - 120);
        for (const ProfileSection& p : m_profile) {
            TE_LOG_INFO("perf", "  {:<32} {:7.3f}", p.name, p.total / frames);
        }
    }
}

void App::profileMark(const char* name) {
    const double ms = m_profileClock.elapsedMs();
    m_profileClock.restart();
    for (ProfileSection& p : m_profile) {
        if (p.name == name) {
            p.sum += ms;
            return;
        }
    }
    m_profile.push_back({name, ms});
}

void App::profileFrameEnd(double frameSeconds) {
    ++m_profileFrames;
    m_profileWindow += frameSeconds;
    const bool counted = ++m_profileTotalFrames > 120; // the first frames (loading, first uploads) are left out
    if (!counted) m_profileTotalFrames = std::min<long long>(m_profileTotalFrames, 120);
    for (ProfileSection& p : m_profile) {
        if (counted) p.total += p.sum - p.lastSum;
        p.lastSum = p.sum;
    }
    if (m_profileWindow < 1.0) return;
    for (ProfileSection& p : m_profile) {
        p.shown = p.sum / m_profileFrames;
        p.sum = 0.0;
        p.lastSum = 0.0;
    }
    m_profileShownFrames = m_profileFrames;
    m_profileFrames = 0;
    m_profileWindow = 0.0;
}

// Rebuilds the visuals of whatever the simulation changed (track, platforms, props, fences, map objects,
// ground paint, vegetation zones).
void App::syncWorldVisuals() {
    const te::rail::TrackNetwork& track = m_sim.track();
    if (m_sim.trackVersion() != m_trackVersionSeen) {
        m_trackVersionSeen = m_sim.trackVersion();
        if (m_streamer.active()) m_trackVisuals.clear(*m_renderer);
        else m_trackVisuals.rebuild(*m_renderer, track, m_assetsDir);
        rebuildMinimap();
        m_trackErrors = track.validate();
        rebuildTrackLabels();
    }

    if (m_sim.platformVersion() != m_platformVersionSeen) {
        m_platformVersionSeen = m_sim.platformVersion();
        m_platformVisuals.rebuild(*m_renderer, m_sim.platforms(), track, m_assetsDir);
    }
    if (m_sim.propVersion() != m_propVersionSeen) {
        m_propVersionSeen = m_sim.propVersion();
        m_propVisuals.rebuild(*m_renderer, m_sim.props(), m_assetsDir);
    }
    if (m_sim.fenceVersion() != m_fenceVersionSeen) {
        m_fenceVersionSeen = m_sim.fenceVersion();
        m_sceneryVisuals.rebuildFences(*m_renderer, m_sim.fences(), m_assetsDir);
    }
    if (m_sim.objectVersion() != m_objectVersionSeen) {
        m_objectVersionSeen = m_sim.objectVersion();
        m_scenery.roads = m_sim.roads();
        m_scenery.buildings = m_sim.buildings();
        m_scenery.trees = m_sim.trees();
        m_sceneryVisuals.rebuild(*m_renderer, m_scenery, m_sim.track(), m_connectors, m_assetsDir);
        m_zoneVersionSeen = 0;
    }
    if (m_sim.paintVersion() != m_paintVersionSeen) {
        m_paintVersionSeen = m_sim.paintVersion();
        m_scenery.paint = m_sim.paint();
        m_sceneryVisuals.rebuildPaint(*m_renderer, m_sim.paint(), m_assetsDir);
        m_zoneVersionSeen = 0;
    }
    if (m_sim.zoneVersion() != m_zoneVersionSeen) {
        m_zoneVersionSeen = m_sim.zoneVersion();
        auto trees = zoneTrees(m_sim.zones(), m_scenery, m_sim.track(), m_sim.platforms(), m_connectors);
        const auto bushes = zoneBushes(m_sim.zones(), m_scenery, m_sim.track(), m_sim.platforms(), m_connectors);
        trees.insert(trees.end(), bushes.begin(), bushes.end());
        m_sceneryVisuals.rebuildZoneTrees(*m_renderer, trees, m_assetsDir);
        if (!m_streamer.active()) {
            if (m_grassJob.valid()) m_grassJob.get(); // the worker reads the field: finish before rebuilding it
            m_grassField.build(m_scenery, m_sim.track(), m_sim.platforms(), m_connectors);
            m_grassDirty = true;
            std::vector<glm::dvec2> near;
            near.reserve(trees.size() + m_scenery.trees.size());
            for (const te::world::Tree& t : trees) near.emplace_back(t.x, t.z);
            for (const te::world::Tree& t : m_scenery.trees) near.emplace_back(t.x, t.z);
            m_ambientSound.setTrees(near);
        }
    }
}

void App::submitScene(double alpha) {
    TE_PROFILE_ZONE();
    updateSound();
    profileMark("scena: dzwiek");
    refreshWorldScenery(m_camera.position, false);
    const te::rail::TrackNetwork& track = m_sim.track();
    syncWorldVisuals();
    {
        // Grass around the camera is picked on a worker thread; only the GPU upload stays on this one.
        if (m_grassJob.valid() && m_grassJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            m_grassTufts = m_grassJob.get();
            m_sceneryVisuals.rebuildGrass(*m_renderer, m_grassTufts, m_assetsDir);
        }
        const glm::dvec2 cam(m_camera.position.x, m_camera.position.z);
        if (!m_grassJob.valid() && (m_grassDirty || glm::length(cam - m_grassCenter) > kGrassRefresh)) {
            m_grassDirty = false;
            m_grassCenter = cam;
            m_grassJob = std::async(std::launch::async, [this, cam] {
                std::vector<te::world::Tree> out;
                m_grassField.query(cam.x, cam.y, kGrassRadius, out);
                return out;
            });
        }
    }

    if (m_editorActive) {
        const auto& in = m_window->input();
        EditorInput ei;
        const auto ws = m_window->windowSize();
        if (!m_ui->wantsMouse() && !m_window->cursorCaptured() && ws.width > 0 && ws.height > 0) {
            const glm::dvec3 dir = m_camera.screenRay(in.mouseX(), in.mouseY(), ws.width, ws.height);
            const glm::dvec3 origin = m_camera.screenRayOrigin(in.mouseX(), in.mouseY(), ws.width, ws.height);
            // Intersect with the top-of-rail plane.
            if (dir.y < -1e-6) {
                const double t = (kTrackHeight - origin.y) / dir.y;
                if (t > 0.0 && t < 20000.0) {
                    ei.hasCursor = true;
                    ei.cursor = origin + dir * t;
                    m_cursorWorld = ei.cursor;
                }
            }
            ei.click = in.wasPressed(MouseButton::Left);
            if (ei.click) m_editorDrag = true;
        }
        if (!in.isDown(MouseButton::Left)) m_editorDrag = false;
        ei.held = m_editorDrag && in.isDown(MouseButton::Left);
        ei.straight = in.isDown(Key::LeftShift);
        if (!m_ui->wantsKeyboard()) ei.rotate = (in.wasPressed(Key::Period) ? 1 : 0) - (in.wasPressed(Key::Comma) ? 1 : 0);
        m_editor.setPlatforms(&m_sim.platforms());
        m_editor.setZones(&m_sim.zones());
        m_editor.setFences(&m_sim.fences());
        m_editor.setObjects(&m_sim.roads(), &m_sim.buildings(), &m_sim.trees());
        if (auto cmd = m_editor.update(ei, track)) {
            m_commands.push(m_sim.currentTick() + 1, 0, *cmd);
        }
        m_editor.drawOverlay(*m_renderer, track);
    }
    if (m_showDebugObjects) {
        m_renderer->debugLine({0, 0, 0}, {5, 0, 0}, rgba(255, 0, 0));
        m_renderer->debugLine({0, 0, 0}, {0, 5, 0}, rgba(0, 255, 0));
        m_renderer->debugLine({0, 0, 0}, {0, 0, 5}, rgba(0, 0, 255));
    }

    // Switch indicators: 12 m of the route that is set, drawn above the rails.
    for (const te::rail::TrackNode& n : track.nodes()) {
        if (!m_showDebugObjects) break;
        if (n.kind != te::rail::NodeKind::Switch) continue;
        const te::rail::EndRef route = n.ends[n.state == te::rail::SwitchState::Straight ? 1 : 2];
        te::rail::TrackPosition p{route.segment, route.end == te::rail::End::Start ? 0.0
                                                     : track.segment(route.segment).curve.length(),
                                  static_cast<te::i8>(route.end == te::rail::End::Start ? 1 : -1)};
        glm::dvec3 prev = track.worldPosition(p);
        for (int i = 1; i <= 12; ++i) {
            const glm::dvec3 cur = track.worldPosition(track.advance(p, i).position);
            m_renderer->debugLine(prev + glm::dvec3(0, 0.3, 0), cur + glm::dvec3(0, 0.3, 0), rgba(255, 220, 40));
            prev = cur;
        }
    }

    if (m_showDebugObjects) {
        for (const te::render::Instance& b : m_bufferStops) m_renderer->drawMesh(m_box, b);
    }
    if (m_editorActive && m_showFouling) {
        for (const TrackLabel& l : m_trackLabels) {
            if (l.kind == TrackLabel::Fouling) m_renderer->debugLine(l.a + glm::dvec3(0, 0.3, 0), l.b + glm::dvec3(0, 0.3, 0), rgba(255, 70, 60));
        }
    }

    profileMark("scena: przebudowy, trawa, edytor");
    // Vehicles are boxes for now. Each body follows the chord between its outer axles / bogies.
    glm::dvec3 leadCenter{0.0};
    m_bodies.clear();
    m_smokeBodies.clear();
    for (const te::dyn::Train& train : m_sim.trains().trains()) {
    for (const te::dyn::TrainVehicle& veh : train.vehicles) {
        const te::dyn::VehicleDef& d = veh.def;
        const te::rail::TrackPosition pos = te::dyn::interpolatedPosition(track, veh, alpha);
        const glm::dvec3 front = track.worldPosition(track.advance(pos, d.axleBase * 0.5).position);
        const glm::dvec3 rear = track.worldPosition(track.advance(pos, -d.axleBase * 0.5).position);
        glm::dvec3 dir = front - rear;
        dir = glm::length(dir) > 1e-6 ? glm::normalize(dir) : track.facing(pos);
        const glm::dvec3 center = (front + rear) * 0.5;
        const bool powered = d.powered();
        const float height = static_cast<float>(d.height);
        const float floor = d.gauge > 1.2 ? 1.0f : 0.5f;
        m_bodies.push_back({center + glm::dvec3(0.0, floor + height * 0.55, 0.0), dir, &d});
        if (const te::render::VehicleModel* model = vehicleModel(d.name, m_sim.skin(veh.id))) {
            te::render::Instance mi;
            mi.position = center;
            mi.rotation = glm::quatLookAt(glm::vec3(dir) * (veh.reversed ? 1.f : -1.f), glm::vec3(0, 1, 0));
            const bool battery = !veh.def.diesel.present || veh.diesel.batteryOn;
            const te::u32 mask = veh.id == m_sim.cabVehicle() && battery ? m_sim.lightMask() : 0u;
            const glm::dvec3 local = glm::inverse(glm::dquat(mi.rotation)) * (m_camera.position - center);
            const bool inside = local.x > model->boundsMin.x && local.x < model->boundsMax.x && local.y > model->boundsMin.y &&
                                local.y < model->boundsMax.y && local.z > model->boundsMin.z && local.z < model->boundsMax.z;
            if (!veh.devicesBound) m_sim.bindCabControls(veh.id, model->cabNames, model->cabKinds);
            std::array<float, te::assets::kCtlCount> controls{};
            if (veh.id == m_sim.cabVehicle()) {
                cabControlValues(veh, controls);
                animateCabControls(veh.id, controls);
                m_cabModel = model;
                m_cabPosition = center;
                m_cabRotation = mi.rotation;
            }
            double& travel = m_wheelTravel[veh.id];
            travel = std::fmod(travel + veh.v * (veh.reversed ? -1.0 : 1.0) * m_frameSeconds, 1.0e4);
            controls[te::assets::kCtlWheel] = static_cast<float>(travel);
            {
                using namespace te::assets;
                const std::size_t vi = static_cast<std::size_t>(&veh - train.vehicles.data());
                const double sgn = veh.reversed ? -1.0 : 1.0;
                const bool frontCoupled = vi > 0 && train.links[vi - 1].coupled;
                const bool rearCoupled = vi + 1 < train.vehicles.size() && train.links[vi].coupled;
                for (const te::render::VehicleModel::Part& p : model->parts) {
                    if (p.control == kCtlBogie1 || p.control == kCtlBogie2) {
                        glm::dvec3 t = track.facing(track.advance(pos, p.pivot.z * sgn).position);
                        if (glm::dot(t, dir) < 0.0) t = -t;
                        controls[p.control] = static_cast<float>(std::atan2(dir.z * t.x - dir.x * t.z, glm::dot(dir, t)));
                    } else if (p.control == kCtlCoupler1 || p.control == kCtlCoupler2) {
                        const bool atFront = (p.boundsMin.z + p.boundsMax.z) * sgn > 0.0;
                        controls[p.control] = (atFront ? frontCoupled : rearCoupled) ? 1.f : 0.f;
                    }
                }
            }
            for (int end = 0; end < 2 && mask != 0; ++end) {
                glm::vec3 sum(0.f);
                int n = 0;
                for (const te::render::VehicleModel::Part& p : model->parts) {
                    if (p.light < end * 3 || p.light >= end * 3 + 3 || p.group != 0 || ((mask >> p.light) & 1u) == 0) continue;
                    sum += (p.boundsMin + p.boundsMax) * 0.5f;
                    ++n;
                }
                if (n == 0) continue;
                const glm::vec3 at = sum / static_cast<float>(n);
                te::render::SpotLight spot;
                spot.position = center + glm::dvec3(mi.rotation * at);
                spot.direction = mi.rotation * glm::normalize(glm::vec3(0.f, -0.06f, at.z >= 0.f ? 1.f : -1.f));
                spot.range = 90.f;                  // ASSUMPTION: headlamp reach for the look, not photometry
                spot.cosHalfAngle = 0.96f;          // ~16 deg
                spot.color = glm::vec3(1.6f, 1.5f, 1.25f);
                m_renderer->addSpotLight(spot);
            }
            {
                glm::dvec3 vel(0.0);
                if (const auto it = m_smokeBodyPrev.find(veh.id); it != m_smokeBodyPrev.end() && m_frameSeconds > 1e-4) {
                    vel = (center - it->second) / m_frameSeconds;
                    if (glm::length(vel) > 80.0) vel = glm::dvec3(0.0);
                }
                m_smokeBodyPrev[veh.id] = center;
                const glm::vec3 ext = glm::max(glm::abs(model->boundsMin), glm::abs(model->boundsMax));
                m_smokeBodies.push_back({center, glm::dquat(mi.rotation), model->boundsMin, model->boundsMax, vel, glm::length(glm::dvec3(ext))});
            }
            const int hover = veh.id == m_sim.cabVehicle() && m_cabCamera ? m_cabHover : -1;
            const auto distance = static_cast<float>(glm::length(m_camera.position - center));
            if (distance > te::render::kVehicleBoxDistance && veh.id != m_sim.cabVehicle()) {
                // LOD: one box of the body's size and a mid colour
                te::render::Instance box;
                box.rotation = mi.rotation;
                box.position = center + glm::dvec3(mi.rotation * ((model->boundsMin + model->boundsMax) * 0.5f));
                box.scale = model->boundsMax - model->boundsMin;
                box.color = rgba(118, 116, 108);
                m_renderer->drawMesh(m_box, box);
            } else {
                m_renderer->drawVehicleModel(*model, mi, mask, inside, controls, distance, hover);
            }
            if (!model->smoke.empty() && d.diesel.present && (veh.diesel.running || veh.diesel.cranking)) {
                // ASSUMPTION (presentation only): 12 puffs/s at idle up to 35 under load; a cold or just started
                // engine smokes black and heavy (cold smoke sinks), clearing as it warms up / after ~10 s.
                const SmokeSettings& ss = m_smokeSettings;
                const double rpmFrac = std::clamp((veh.diesel.rpm - d.diesel.idleRpm) / std::max(1.0, d.diesel.maxRpm - d.diesel.idleRpm), 0.0, 1.0);
                const double load = std::clamp(veh.diesel.output * 0.7 + rpmFrac * 0.3, 0.0, 1.0);
                const double start = veh.diesel.cranking ? 1.0 : std::exp(-veh.diesel.runTime / 25.0); // eases off over ~1 min
                const double warmth = std::clamp((veh.diesel.coolant - 20.0) / 55.0, 0.0, 1.0);
                const double cold = std::clamp(std::max(start, 1.0 - warmth) * ss.cold, 0.0, 1.0);
                glm::dvec3 exhaustVel(0.0);
                if (const auto it = m_smokeBodyPrev.find(veh.id); it != m_smokeBodyPrev.end() && m_frameSeconds > 1e-4) {
                    exhaustVel = (center - it->second) / m_frameSeconds;
                    if (glm::length(exhaustVel) > 80.0) exhaustVel = glm::dvec3(0.0);
                }
                double& emit = m_smokeEmit[veh.id];
                emit += m_frameSeconds * (8.0 + 30.0 * rpmFrac + 12.0 * load + 25.0 * cold) * ss.density * kSmokeRate;
                for (; emit >= 1.0; emit -= 1.0) {
                    for (const glm::vec3& at : model->smoke) {
                        if (m_smoke.size() >= kMaxSmokePuffs) break;
                        auto rnd = [&] {
                            m_smokeSeed = m_smokeSeed * 1664525u + 1013904223u;
                            return static_cast<float>(m_smokeSeed >> 8) / 16777216.f;
                        };
                        SmokePuff p;
                        p.position = center + glm::dvec3(mi.rotation * at);
                        const auto c = static_cast<float>(cold);
                        const auto rf = static_cast<float>(rpmFrac);
                        const auto ld = static_cast<float>(load);
                        // Warm: light, see-through wisps that rise; more revs = more, bigger, thicker. Cold: dense dark
                        // clouds that hardly rise, sink and spread out sideways.
                        const float spreadAngle = rnd() * 6.2831853f;
                        const float spread = (0.12f + 0.2f * rf + 0.3f * c) * (0.6f + 0.4f * rnd());
                        p.velocity = glm::dvec3(std::cos(spreadAngle) * spread, glm::mix(1.5f + 5.0f * rf, 0.5f, c) * ss.rise,
                                                std::sin(spreadAngle) * spread);
                        p.deflect = exhaustVel * 0.7; // leaves the stack at the loco's speed, the air slows it within ~0.3 s
                        p.life = glm::mix(4.f + rnd() * 2.f, 10.f + rnd() * 4.f, c) * ss.life; // warm smoke clears sooner
                        p.size = (0.22f + 0.35f * rf + 0.45f * c) * (0.85f + 0.3f * rnd()) * ss.size;
                        p.growth = 2.5f + 2.f * rf + 3.f * c;
                        p.spin = rnd() * 6.28f;
                        p.drift = glm::dvec3(std::cos(spreadAngle), 0.0, std::sin(spreadAngle)) * static_cast<double>(0.5f + 0.7f * rnd());
                        p.heavy = c;
                        p.alpha = std::clamp(glm::mix(0.35f + 0.35f * rf + 0.2f * ld, 1.f, c), 0.f, 1.f);
                        p.floor = center.y + 0.6; // ASSUMPTION: settles about rail height, spreads along the ground
                        p.shade = std::clamp(glm::mix(0.62f - 0.2f * ld - 0.12f * rf, 0.07f, c) / ss.darkness, 0.03f, 0.9f) + 0.04f * rnd();
                        m_smoke.push_back(p);
                    }
                }
            }
            if (veh.id == m_sim.cabVehicle()) {
                leadCenter = center;
                if (model->cabMin != model->cabMax) {
                    // Seated driver eye from the .mmd (driver1sitpos); else ASSUMPTION: behind the throttle lever, 0.55 m above it.
                    glm::vec3 eye((model->cabMin.x + model->cabMax.x) * 0.5f, model->cabMin.y + 1.6f,
                                  model->cabMin.z + (model->cabMax.z - model->cabMin.z) * 0.45f);
                    if (model->hasDriverEye) eye = model->driverEye;
                    for (const te::render::VehicleModel::Part& p : model->parts) {
                        if (model->hasDriverEye || p.group != 2 || p.control != te::assets::kCtlThrottle) continue;
                        const float inward = p.pivot.x > eye.x ? -1.f : 1.f;
                        eye = p.pivot + glm::vec3(inward * 0.3f, 0.55f, -0.75f);
                        break;
                    }
                    m_cabEye = center + glm::dvec3(mi.rotation * eye);
                    const glm::vec3 ahead = mi.rotation * glm::vec3(0.f, 0.f, 1.f);
                    const float heading = std::atan2(-ahead.x, -ahead.z);
                    if (m_cabAim) {
                        m_camera.yaw = heading;
                        m_cabAim = false;
                    } else if (m_cabHeading) {
                        const float turn = std::remainder(heading - *m_cabHeading, 6.2831853f);
                        if (std::abs(turn) < 0.5f) m_camera.yaw += turn; // view turns with the cab (a jump = other loco)
                    }
                    m_cabHeading = heading;
                }
            }
            continue;
        }
        te::render::Instance v;
        v.position = center + glm::dvec3(0.0, floor + height * 0.5, 0.0);
        v.rotation = glm::quatLookAt(-glm::vec3(dir), glm::vec3(0, 1, 0)); // +Z -> dir
        v.scale = {static_cast<float>(d.width), height, static_cast<float>(d.length) - 0.4f};
        const bool loaded = d.name.find("loaded") != std::string::npos;
        v.color = powered ? rgba(200, 120, 40) : loaded ? rgba(95, 70, 55) : rgba(120, 130, 140);
        m_renderer->drawMesh(m_box, v);
        drawRunningGear(track, pos, center, dir, d, floor);
        if (veh.id == m_sim.cabVehicle()) leadCenter = center;
        if (powered) {
            // Headlight on the loco's own front (cab 1), white when it is the driven one.
            const glm::dvec3 ahead = dir * (veh.reversed ? -1.0 : 1.0);
            te::render::Instance nose = v;
            nose.position = center + ahead * (d.length * 0.5 - 0.15) + glm::dvec3(0.0, floor + height * 0.75, 0.0);
            nose.scale = {0.6f, 0.4f, 0.2f};
            nose.color = veh.id == m_sim.cabVehicle() ? rgba(250, 250, 220) : rgba(90, 90, 90);
            m_renderer->drawMesh(m_box, nose);
        }
    }
    }

    profileMark("scena: pojazdy");
    {
        const float dt = static_cast<float>(std::min(m_frameSeconds, 0.1));
        for (SmokePuff& p : m_smoke) {
            p.age += dt;
            p.position += (p.velocity + p.deflect) * static_cast<double>(dt);
            p.velocity *= std::exp(-0.6 * dt);
            p.deflect *= std::exp(-4.0 * dt); // back to its own motion ~0.3 s after leaving an obstacle
            {
                // a puff gets lighter as it spreads: cold smoke first sinks, then lifts as it thins out
                const double t = p.age / p.life;
                const double heavyNow = p.heavy * (1.0 - t) * (1.0 - t);
                p.velocity.y += (0.35 * t - 1.2 * heavyNow) * dt;
            }
            if (p.position.y < p.floor) {
                p.position.y = p.floor;
                p.velocity.y = 0.0;
            }
            p.position += m_wind * static_cast<double>(dt); // carried by the wind
            // turbulence: each puff drifts its own way and the cloud widens as it ages (cold smoke spreads most)
            p.velocity += p.drift * ((0.12 + 0.3 * p.heavy) * dt);
        }
        std::erase_if(m_smoke, [](const SmokePuff& p) { return p.age >= p.life; });
        for (const SmokePuff& p : m_smoke) {
            if (m_cabCamera && glm::length(p.position - m_camera.position) < kCabSmokeClear) continue;
            const float t = p.age / p.life;
            te::render::Instance inst;
            inst.position = p.position;
            inst.rotation = glm::angleAxis(p.spin + t * 1.5f, glm::normalize(glm::vec3(0.3f, 1.f, 0.2f)));
            const float size = p.size * (1.f + t * p.growth);
            inst.scale = glm::vec3(size);
            const auto g = static_cast<te::u8>(std::clamp(p.shade + t * 0.25f, 0.f, 1.f) * 255.f);
            // the same smoke in a bigger puff is thinner: cover falls with the puff's growth, and fades out at the end
            const float grown = 1.f + t * p.growth;
            const float puffAlpha = m_smokeSettings.opacity * p.alpha * std::pow(grown, -0.8f) * std::pow(1.f - t, 0.7f) * std::min(1.f, t * 60.f);
            inst.color = rgba(g, g, g, static_cast<te::u8>(std::clamp(puffAlpha, 0.f, 1.f) * 255.f));
            m_renderer->drawMesh(m_box, inst);
        }
    }
    profileMark("scena: dym");
    if (m_cabCamera && m_cabEye) {
        m_camera.position = *m_cabEye;
    } else if (m_followTrain) {
        const glm::dvec3 target = leadCenter + glm::dvec3(0.0, 2.0, 0.0);
        m_camera.position = target - glm::dvec3(m_camera.forward()) * m_followDistance;
    }
}

// Wheels as dark blocks under the body: bogies swivel with the track (frame + their axles),
// a rigid frame keeps all axles in line with the body (WLs150 "C").
void App::drawRunningGear(const te::rail::TrackNetwork& track, const te::rail::TrackPosition& pos,
                          const glm::dvec3& center, const glm::dvec3& dir, const te::dyn::VehicleDef& d, float floor) {
    const bool narrow = d.gauge < 1.2;
    const float wheel = narrow ? 0.6f : 0.9f;   // ASSUMPTION: drawing only
    const float span = static_cast<float>(d.gauge) + 0.25f;
    const glm::vec3 up{0, 1, 0};
    auto block = [&](const glm::dvec3& at, const glm::dvec3& along, glm::vec3 scale, te::u32 color) {
        te::render::Instance i;
        i.position = at;
        i.rotation = glm::quatLookAt(-glm::vec3(along), up);
        i.scale = scale;
        i.color = color;
        m_renderer->drawMesh(m_box, i);
    };
    const int axles = std::max(d.axles, 2);
    if (d.rigidFrame) {
        for (int a = 0; a < axles; ++a) {
            const double off = d.axleBase * (static_cast<double>(a) / (axles - 1) - 0.5);
            block(center + dir * off + glm::dvec3(0.0, wheel * 0.5, 0.0), dir, {span, wheel, wheel * 0.9f}, rgba(40, 40, 42));
        }
        block(center + glm::dvec3(0.0, floor - 0.1, 0.0), dir,
              {span - 0.1f, 0.2f, static_cast<float>(d.axleBase) + wheel}, rgba(55, 55, 58));
        return;
    }
    const double wheelbase = narrow ? 1.7 : 2.5; // ASSUMPTION: bogie wheelbase for drawing
    const int perBogie = std::max(axles / 2, 1);
    for (const double side : {-0.5, 0.5}) {
        const te::rail::TrackPosition bp = track.advance(pos, d.axleBase * side).position;
        const glm::dvec3 bc = track.worldPosition(bp);
        const glm::dvec3 bd = track.facing(bp);
        const glm::dvec3 flat = glm::length(glm::dvec2(bd.x, bd.z)) > 1e-6 ? bd : dir;
        block(bc + glm::dvec3(0.0, wheel * 0.65, 0.0), flat,
              {span - 0.1f, wheel * 0.45f, static_cast<float>(wheelbase) + wheel * 0.6f}, rgba(55, 55, 58));
        for (int a = 0; a < perBogie; ++a) {
            const double off = perBogie == 1 ? 0.0 : wheelbase * (static_cast<double>(a) / (perBogie - 1) - 0.5);
            block(bc + flat * off + glm::dvec3(0.0, wheel * 0.5, 0.0), flat, {span, wheel, wheel * 0.9f}, rgba(40, 40, 42));
        }
    }
}

const te::render::VehicleModel* App::vehicleModel(const std::string& vehicleName, const std::string& skinStem) {
    const std::string key = vehicleName + "#" + skinStem;
    auto it = m_vehicleModels.find(key);
    if (it == m_vehicleModels.end()) {
        std::optional<te::render::VehicleModel> loaded;
        if (const auto path = m_modelPaths.find(vehicleName); path != m_modelPaths.end()) {
            const auto skins = te::assets::loadSkinList(path->second.parent_path());
            const auto found = std::find_if(skins.begin(), skins.end(), [&](const te::assets::SkinEntry& e) { return e.stem == skinStem; });
            const auto skin = found == skins.end() ? 0 : found - skins.begin();
            const std::filesystem::path file =
                skins.empty() ? path->second : path->second.parent_path() / skins[static_cast<te::usize>(skin)].modelFile();
            auto model = m_renderer->loadVehicleModel(file, static_cast<te::usize>(skin));
            if (model) {
                loaded = std::move(model).value();
            } else {
                TE_LOG_ERROR("app", "{}", model.error().message);
            }
        }
        it = m_vehicleModels.emplace(key, std::move(loaded)).first;
    }
    return it->second ? &*it->second : nullptr;
}

void App::loadVehicles() {
    const std::filesystem::path dir = m_assetsDir / "mods" / "vehicles";
    m_vehicleSkins.clear();
    m_vehicleDirs.clear();
    if (m_options.exportVehicles) {
        std::filesystem::create_directories(dir);
        for (const auto& [stem, def] : te::dyn::builtinVehicles()) {
            std::filesystem::create_directories(dir / stem);
            if (auto r = te::dyn::saveVehicleDef(dir / stem / (stem + ".veh"), def); !r) {
                TE_LOG_ERROR("app", "{}", r.error().message);
            }
        }
        TE_LOG_INFO("app", "vehicles exported to {}", dir.string());
    }
    std::vector<std::pair<std::string, te::dyn::VehicleDef>> defs;
    for (const std::filesystem::path& file : te::world::scanModFiles(dir, ".veh")) {
        auto def = te::dyn::loadVehicleDef(file);
        if (!def) {
            TE_LOG_ERROR("app", "{}", def.error().message);
            continue;
        }
        const std::filesystem::path model = file.parent_path() / "model" / "model.785m";
        m_vehicleDirs[file.stem().string()] = file.parent_path();
        if (std::filesystem::is_regular_file(model)) {
            m_modelPaths[def.value().name] = model;
            m_vehicleSkins[file.stem().string()] = te::assets::loadSkinList(model.parent_path());
        }
        defs.emplace_back(file.stem().string(), std::move(def).value());
    }
    TE_LOG_INFO("app", "{} vehicle files loaded", defs.size());
    m_sim.setVehicles(defs);
    if (const auto text = readText(m_assetsDir / "mods" / "consists" / "default.txt")) {
        if (auto consist = te::world::parseConsistFile(*text)) {
            m_sim.setConsists(consist.value().train, consist.value().cut);
        } else {
            TE_LOG_ERROR("app", "consists/default.txt: {}", consist.error().message);
        }
    }
}

void App::loadTurnouts() {
    m_turnouts.clear();
    const std::filesystem::path dir = m_assetsDir / "mods" / "tracks";
    for (const std::filesystem::path& f : te::world::scanModFiles(dir, ".txt")) {
        const auto text = readText(f);
        if (!text) continue;
        auto list = te::world::parseTurnoutFile(*text);
        if (!list) {
            TE_LOG_ERROR("app", "{}: {}", f.filename().string(), list.error().message);
            continue;
        }
        for (te::world::TurnoutPrefab& t : list.value()) m_turnouts.push_back(std::move(t));
    }
    TE_LOG_INFO("app", "{} turnout prefabs loaded", m_turnouts.size());
    m_editor.setTurnouts(&m_turnouts);
    m_editor.setPropModels(listPropModels(m_assetsDir));
}

void App::saveUserTurnout(const te::world::TurnoutPrefab& t) {
    const std::filesystem::path dir = m_assetsDir / "mods" / "tracks";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path file = dir / "user.txt";
    const bool fresh = !std::filesystem::exists(file);
    std::ofstream out(file, std::ios::app | std::ios::binary);
    if (fresh) out << "# The player's own turnouts (editor: 2 Switch > custom > save to my list)\n";
    out << te::world::formatTurnout(t);
    m_mapMessage = out ? "turnout " + t.name + " saved to mods/tracks/user.txt" : "cannot write " + file.string();
    out.close();
    loadTurnouts();
}

void App::rebuildMinimap() {
    const te::rail::TrackNetwork& track = m_sim.track();
    m_minimapLines.clear();
    glm::dvec2 lo(1e300);
    glm::dvec2 hi(-1e300);
    for (const te::rail::TrackSegment& seg : track.segments()) {
        auto& line = m_minimapLines.emplace_back();
        const double len = seg.curve.length();
        const int n = seg.curve.isStraight() ? 1 : std::max(2, static_cast<int>(len / 4.0));
        for (int i = 0; i <= n; ++i) {
            const glm::dvec3 p = seg.curve.position(len * i / n);
            line.emplace_back(p.x, p.z);
            lo = glm::min(lo, line.back());
            hi = glm::max(hi, line.back());
        }
    }
    if (lo.x <= hi.x) {
        m_mapCenter = (lo + hi) * 0.5;
        m_fullMapRange = std::max(100.0, std::max(hi.x - lo.x, hi.y - lo.y) * 0.55);
    }
}

namespace {

// Compact panel style: small frames, tight spacing.
struct CompactStyle {
    CompactStyle() {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {5.f, 2.f});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3.f, 3.f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7.f, 6.f});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.f);
    }
    ~CompactStyle() { ImGui::PopStyleVar(5); }
    CompactStyle(const CompactStyle&) = delete;
    CompactStyle& operator=(const CompactStyle&) = delete;
};

constexpr ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse;
constexpr float kKey = 30.f; // square-ish button width

// Small toggle-looking button; `tone` 0 green, 1 white lamp, 2 red lamp.
bool keyButton(const char* label, bool on, float width = kKey, int tone = 0) {
    static constexpr ImVec4 kOn[] = {{0.20f, 0.60f, 0.30f, 1.f}, {0.85f, 0.85f, 0.75f, 1.f}, {0.80f, 0.15f, 0.12f, 1.f}};
    ImGui::PushStyleColor(ImGuiCol_Button, on ? kOn[tone] : ImVec4(0.22f, 0.22f, 0.25f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Text, on && tone == 1 ? ImVec4(0.05f, 0.05f, 0.05f, 1.f) : ImVec4(0.92f, 0.92f, 0.92f, 1.f));
    const bool pressed = ImGui::Button(label, {width, 0.f});
    ImGui::PopStyleColor(2);
    return pressed;
}

void label(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", text);
    ImGui::SameLine(58.f);
}

void miniBar(const char* name, double value, double max, const char* text, ImVec4 color) {
    label(name);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(static_cast<float>(std::clamp(value / max, 0.0, 1.0)), {140.f, 0.f}, text);
    ImGui::PopStyleColor();
}

} // namespace

void App::drawDieselPanel(const te::dyn::Train& train) {
    (void)train;
    const te::dyn::TrainVehicle* cab = m_sim.cabVehicleState();
    if (!cab || !cab->def.diesel.present) return;
    const te::dyn::DieselDef& def = cab->def.diesel;
    const te::dyn::DieselState& d = cab->diesel;
    const te::TickIndex next = m_sim.currentTick() + 1;
    label("Silnik");
    auto toggle = [&](const char* text, bool on, LocoSwitch which) {
        if (keyButton(text, on, 0.f)) m_commands.push(next, 0, LocoSwitchCommand{cab->id, which, !on});
        ImGui::SameLine();
    };
    toggle("BAT", d.batteryOn, LocoSwitch::Battery);
    toggle("PAL", d.fuelPumpOn, LocoSwitch::FuelPump);
    toggle("OLEJ", d.oilPumpOn, LocoSwitch::OilPump);
    toggle("SHP", d.vigilanceOn, LocoSwitch::Vigilance);
    keyButton("START", d.starterHeld, 0.f);
    const bool starter = ImGui::IsItemActive();
    if (starter != d.starterHeld) m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Starter, starter});
    ImGui::SameLine();
    keyButton("STOP", d.stopHeld, 0.f);
    const bool stop = ImGui::IsItemActive();
    if (stop != d.stopHeld) m_commands.push(next, 0, LocoSwitchCommand{cab->id, LocoSwitch::Stop, stop});
    ImGui::SameLine();
    if (keyButton("AUTO", false, 0.f)) m_commands.push(next, 0, AutostartCommand{cab->id});
    if (d.vigilanceOn) {
        ImGui::SameLine();
        const bool warn = d.vigilanceWarn || d.vigilanceTripped;
        ImGui::PushStyleColor(ImGuiCol_Button, warn ? ImVec4(0.85f, 0.55f, 0.1f, 1.f) : ImVec4(0.22f, 0.22f, 0.25f, 1.f));
        if (ImGui::Button("CZUWAK")) m_commands.push(next, 0, VigilanceCommand{cab->id});
        ImGui::PopStyleColor();
    }
    if (m_cabModel && !m_cabModel->cabNames.empty()) {
        using namespace te::assets;
        label("Pojazd");
        int shown = 0;
        for (std::size_t gi = 0; gi < m_cabModel->cabNames.size() && gi < cab->cabExtra.size(); ++gi) {
            const std::uint8_t kind = gi < m_cabModel->cabKinds.size() ? m_cabModel->cabKinds[gi] : kCabSwitch;
            if (kind != kCabSwitch && kind != kCabButton && kind != kCabSelector && kind != kCabKnob) continue;
            const std::string name = te::dyn::cabLabel(m_cabModel->cabNames[gi]);
            const bool on = cab->cabExtra[gi] > 0.5f;
            const te::u8 index = static_cast<te::u8>(gi);
            if (kind == kCabSelector || kind == kCabKnob) {
                const bool stepped = kind == kCabSelector;
                const float step = stepped ? 1.f : 0.1f;
                float v = cab->cabExtra[gi];
                ImGui::PushID(static_cast<int>(gi));
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", name.c_str());
                ImGui::SameLine();
                bool changed = false;
                if (keyButton("-", false)) v -= step, changed = true;
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::Text(stepped ? "%2.0f" : "%.1f", v);
                ImGui::SameLine();
                if (keyButton("+", false)) v += step, changed = true;
                ImGui::PopID();
                if (changed) m_commands.push(next, 0, CabControlCommand{cab->id, index, std::clamp(v, stepped ? 1.f : 0.f, stepped ? 10.f : 1.f)});
            } else if (kind == kCabSwitch) {
                if (keyButton(name.c_str(), on, 0.f)) m_commands.push(next, 0, CabControlCommand{cab->id, index, on ? 0.f : 1.f});
            } else {
                keyButton(name.c_str(), on, 0.f);
                const bool held = ImGui::IsItemActive();
                if (held != on) m_commands.push(next, 0, CabControlCommand{cab->id, index, held ? 1.f : 0.f});
            }
            if (++shown % 6 != 0) ImGui::SameLine();
        }
        if (shown % 6 != 0) ImGui::NewLine();
    }
    static constexpr const char* kStop[] = {"", "zgaszony", "brak paliwa", "cisn. oleju", "przegrzanie", "zdlawiony"};
    const bool hot = d.coolant >= def.coolantWarn;
    ImGui::TextDisabled("%s %.0f obr   woda %.0f C   olej %.1f bar   aku %.0f%%   paliwo %.0f l",
                        d.running ? "pracuje" : (d.cranking ? "rozruch" : "stoi"), d.rpm, d.coolant, d.oilPressure,
                        d.charge * 100.0, d.fuel);
    if (hot) ImGui::TextColored({1.f, 0.45f, 0.2f, 1.f}, "silnik przegrzany");
    if (d.vigilanceTripped) ImGui::TextColored({1.f, 0.3f, 0.2f, 1.f}, "CZUWAK: hamowanie nagle");
    if (d.motorTripped) ImGui::TextColored({1.f, 0.3f, 0.2f, 1.f}, "silniki trakcyjne przeciazone");
    if (!d.running && !d.cranking && d.lastStop != te::dyn::DieselStop::None && d.lastStop != te::dyn::DieselStop::Commanded) {
        ImGui::TextColored({1.f, 0.4f, 0.2f, 1.f}, "stop: %s", kStop[static_cast<int>(d.lastStop)]);
    }
}

// Read-only gauges of the driven loco (F2 in play mode).
void App::drawCabDashboard() {
    if (!m_showDashboard || m_editorActive || m_options.hideUi || !m_sim.hasVehicle()) return;
    const te::dyn::Train& train = m_sim.train();
    const te::dyn::TrainControls& c = train.controls;
    const te::dyn::TrainVehicle* cab = m_sim.cabVehicleState();
    const te::dyn::AirState& air = cab ? cab->air : train.vehicles.front().air;
    const CompactStyle style;
    ImGui::SetNextWindowPos({10.f, ImGui::GetIO().DisplaySize.y - 220.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.75f);
    if (!ImGui::Begin("Wskazniki (F2)", &m_showDashboard, kPanelFlags)) {
        ImGui::End();
        return;
    }
    {
        char speed[32];
        std::snprintf(speed, sizeof(speed), "%3.0f km/h", std::abs(train.speed()) * 3.6);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), 24.f, at, IM_COL32(255, 255, 255, 255), speed);
        static constexpr const char* kRev[] = {"T", "0", "P"};
        ImGui::Dummy({120.f, 26.f});
        ImGui::SameLine();
        ImGui::TextColored({0.4f, 0.9f, 0.5f, 1.f}, "%s", kRev[std::clamp<int>(c.reverser, -1, 1) + 1]);
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%d / %d", c.notch, train.maxNotch());
    miniBar("Nast.", c.notch, std::max(1, train.maxNotch()), buf, {0.95f, 0.6f, 0.15f, 1.f});
    const auto notches = valveNotches(cabValve(train));
    label("Kran");
    ImGui::TextUnformatted(notches.empty() ? "-" : notches[static_cast<std::size_t>(currentNotch(notches, c.air))].name);
    std::snprintf(buf, sizeof(buf), "%.0f %%", c.air.independent * 100.0);
    miniBar("Pomoc.", c.air.independent, 1.0, buf, {0.4f, 0.6f, 0.95f, 1.f});
    std::snprintf(buf, sizeof(buf), "%.2f%s", air.main, air.compressorOn ? " spr" : "");
    miniBar("ZG", air.main, 10.0, buf, {0.6f, 0.6f, 0.65f, 1.f});
    std::snprintf(buf, sizeof(buf), "%.2f", air.pipe);
    miniBar("PG", air.pipe, 6.0, buf, {0.3f, 0.8f, 0.4f, 1.f});
    std::snprintf(buf, sizeof(buf), "%.2f", air.brakeCylinder());
    miniBar("CH", air.brakeCylinder(), 4.0, buf, {0.9f, 0.3f, 0.25f, 1.f});
    if (cab && cab->def.diesel.present) {
        std::snprintf(buf, sizeof(buf), "%.0f", cab->diesel.rpm);
        miniBar("Obroty", cab->diesel.rpm, 1000.0, buf, {0.85f, 0.75f, 0.3f, 1.f});
    }
    if (c.air.releaser || c.sand) ImGui::TextColored({1.f, 0.7f, 0.2f, 1.f}, "%s%s", c.air.releaser ? "ODLUZN. " : "", c.sand ? "PIASEK" : "");
    ImGui::End();
}

void App::drawHud() {
    if (m_editorActive || m_options.hideUi || m_pauseMenu || !m_sim.hasVehicle() || m_depot || fullScreenTool()) return;
    const te::dyn::Train& train = m_sim.train();
    const te::dyn::TrainControls& c = train.controls;
    const te::dyn::TrainVehicle* cab = m_sim.cabVehicleState();
    const te::dyn::AirState& air = cab ? cab->air : train.vehicles.front().air;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* display = ui::displayFont();
    ImFont* text = ui::textFont();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float h = 92.f, margin = 20.f;
    const ImVec2 o{margin, screen.y - margin - h};
    auto textAt = [&](ImFont* f, float size, ImVec2 at, ImU32 color, const char* s) { dl->AddText(f, size, at, color, s); };
    auto width = [&](ImFont* f, float size, const char* s) { return f->CalcTextSizeA(size, FLT_MAX, 0.f, s).x; };
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    float x = o.x + 22.f;
    const float top = o.y + 12.f;
    std::vector<float> dividers;
    // speed
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.0f", std::abs(train.speed()) * 3.6);
    const float speedRight = x + width(display, 64.f, "000");
    textAt(display, 64.f, {speedRight - width(display, 64.f, buf), top - 4.f}, ui::kSignWhite, buf);
    textAt(text, 18.f, {speedRight + 8.f, top + 38.f}, ui::kConcrete, "km/h");
    x = speedRight + 8.f + width(text, 18.f, "km/h") + 18.f;
    static constexpr const char* kRev[] = {"T", "0", "P"};
    const int rev = std::clamp<int>(c.reverser, -1, 1);
    const ImVec2 plate{x, top + 10.f};
    dl->AddRectFilled(plate, {plate.x + 40.f, plate.y + 44.f}, rev == 0 ? ui::kNavy : ui::kPoster);
    const char* rs = kRev[rev + 1];
    textAt(display, 32.f, {plate.x + 20.f - width(display, 32.f, rs) * 0.5f, plate.y + 5.f}, rev == 0 ? ui::kSignWhite : ui::kNavy, rs);
    x += 40.f + 24.f;
    dividers.push_back(x - 12.f);
    // controller notches
    const int maxNotch = std::max(1, train.maxNotch());
    textAt(text, 17.f, {x, top}, ui::kConcrete, "Nastawnik");
    const float segW = std::clamp(150.f / static_cast<float>(maxNotch), 6.f, 22.f);
    for (int i = 0; i < maxNotch; ++i) {
        const ImVec2 a{x + i * segW, top + 30.f};
        dl->AddRectFilled(a, {a.x + segW - 3.f, a.y + 26.f}, i < c.notch ? ui::kPoster : ui::kNavy);
    }
    std::snprintf(buf, sizeof(buf), "%d", c.notch);
    const float segEnd = x + maxNotch * segW;
    textAt(display, 30.f, {segEnd + 8.f, top + 26.f}, ui::kSignWhite, buf);
    x = segEnd + 8.f + width(display, 30.f, "00") + 24.f;
    dividers.push_back(x - 12.f);
    // brake pipe and cylinder
    auto bar = [&](const char* name, double value, double full, ImU32 color, float y) {
        textAt(text, 17.f, {x, y}, ui::kConcrete, name);
        const ImVec2 a{x + 34.f, y + 6.f};
        const float w = 150.f;
        dl->AddRectFilled(a, {a.x + w, a.y + 10.f}, ui::kNavy);
        dl->AddRectFilled(a, {a.x + w * static_cast<float>(std::clamp(value / full, 0.0, 1.0)), a.y + 10.f}, color);
        char v[16];
        std::snprintf(v, sizeof(v), "%.2f", value);
        textAt(display, 20.f, {a.x + w + 10.f, y - 2.f}, ui::kSignWhite, v);
    };
    bar("PG", air.pipe, 6.0, ui::kSignWhite, top + 4.f);
    bar("CH", air.brakeCylinder(), 4.0, ui::kSignal, top + 38.f);
    x += 34.f + 150.f + 10.f + width(display, 20.f, "0.00") + 24.f;
    dividers.push_back(x - 12.f);
    // driver's brake valve
    const auto notches = valveNotches(cabValve(train));
    textAt(text, 17.f, {x, top}, ui::kConcrete, "Kran");
    const char* valve = notches.empty() ? "" : notches[static_cast<std::size_t>(currentNotch(notches, c.air))].name;
    textAt(display, 26.f, {x, top + 28.f}, ui::kSignWhite, valve);
    x += std::max(width(display, 26.f, valve), width(text, 17.f, "Kran")) + 24.f;
    // vigilance
    if (cab && cab->def.diesel.present && cab->diesel.vigilanceOn && (cab->diesel.vigilanceWarn || cab->diesel.vigilanceTripped)) {
        dividers.push_back(x - 12.f);
        const bool tripped = cab->diesel.vigilanceTripped;
        const bool blinkOn = tripped || std::fmod(ImGui::GetTime(), 0.6) < 0.35;
        const ImVec2 a{x, top + 8.f};
        const float w = width(display, 26.f, "Czuwak") + 28.f;
        if (blinkOn) dl->AddRectFilled(a, {a.x + w, a.y + 48.f}, tripped ? ui::kSignal : ui::kPoster);
        textAt(display, 26.f, {a.x + 14.f, a.y + 9.f}, blinkOn ? (tripped ? ui::kSignWhite : ui::kNavy) : ui::kPoster, "Czuwak");
        x += w + 24.f;
    }
    if (c.air.releaser || c.sand) {
        dividers.push_back(x - 12.f);
        const char* what = c.air.releaser && c.sand ? "Odluźniacz, piasek" : c.air.releaser ? "Odluźniacz" : "Piasek";
        textAt(display, 24.f, {x, top + 26.f}, ui::kPoster, what);
        x += width(display, 24.f, what) + 24.f;
    }
    const ImVec2 end{x - 2.f, o.y + h};
    for (const float dx : dividers) dl->AddLine({dx, o.y + 16.f}, {dx, end.y - 16.f}, IM_COL32(244, 244, 239, 40));
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(o, end, IM_COL32(11, 30, 58, 225));
    dl->AddRectFilled(o, {o.x + 4.f, end.y}, ui::kPoster);
    dl->ChannelsMerge();
}

// Clickable control desk of the driven loco (F3 in play mode).
void App::drawCabPanel() {
    if (!m_showCabPanel || m_editorActive || m_options.hideUi || !m_sim.hasVehicle()) {
        m_panelReleaser = m_panelSand = m_panelHorn = m_panelHornHigh = false;
        return;
    }
    const te::dyn::Train& train = m_sim.train();
    const te::dyn::TrainControls& c = train.controls;
    const te::dyn::TrainVehicle* cab = m_sim.cabVehicleState();
    if (!cab) return;
    const te::TickIndex next = m_sim.currentTick() + 1;
    const CompactStyle style;
    ImGui::SetNextWindowPos({330.f, ImGui::GetIO().DisplaySize.y - 240.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.8f);
    if (!ImGui::Begin("Pulpit (F3)", &m_showCabPanel, kPanelFlags)) {
        ImGui::End();
        return;
    }

    label("Nast.");
    if (keyButton("-", false)) m_commands.push(next, 0, SetThrottleCommand{static_cast<te::i8>(c.notch - 1)});
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%2d/%d", c.notch, train.maxNotch());
    ImGui::SameLine();
    if (keyButton("+", false)) m_commands.push(next, 0, SetThrottleCommand{static_cast<te::i8>(std::min(train.maxNotch(), c.notch + 1))});
    ImGui::SameLine(0.f, 14.f);
    static constexpr const char* kRev[] = {"T", "0", "P"};
    for (int r = -1; r <= 1; ++r) {
        if (keyButton(kRev[r + 1], c.reverser == r, 24.f)) m_commands.push(next, 0, SetReverserCommand{static_cast<te::i8>(r)});
        ImGui::SameLine();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::Text(" %3.0f km/h", std::abs(train.speed()) * 3.6);

    const auto notches = valveNotches(cabValve(train));
    if (!notches.empty()) {
        label("Kran");
        const int cur = currentNotch(notches, c.air);
        for (int i = 0; i < static_cast<int>(notches.size()); ++i) {
            const ValveNotch& n = notches[static_cast<std::size_t>(i)];
            if (keyButton(n.brief, i == cur, 0.f, n.position == te::dyn::ValvePosition::Emergency ? 2 : 0)) {
                m_commands.push(next, 0, SetBrakeValveCommand{static_cast<te::u8>(n.position), static_cast<te::u8>(std::lround(n.service * 100.0))});
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", n.name);
            if (i + 1 < static_cast<int>(notches.size())) ImGui::SameLine();
        }
    }
    label("Pomoc.");
    int indep = static_cast<int>(std::lround(c.air.independent * 100.0));
    ImGui::SetNextItemWidth(110.f);
    if (ImGui::SliderInt("##indep", &indep, 0, 100, "%d%%")) m_commands.push(next, 0, SetIndependentBrakeCommand{static_cast<te::u8>(indep)});
    ImGui::SameLine();
    keyButton("ODL", c.air.releaser, 0.f);
    m_panelReleaser = ImGui::IsItemActive();
    ImGui::SameLine();
    keyButton("PIAS", c.sand, 0.f);
    m_panelSand = ImGui::IsItemActive();
    ImGui::SameLine();
    if (keyButton("RECZNY", cab->handbrakeOn, 0.f, cab->handbrakeOn ? 2 : 0)) m_commands.push(next, 0, HandbrakeCommand{cab->id, !cab->handbrakeOn});
    ImGui::SameLine();
    if (keyButton("PODSW", m_sim.instrumentLight(), 0.f)) m_commands.push(next, 0, SetCabLightsCommand{!m_sim.instrumentLight(), m_sim.cabLight()});
    ImGui::SameLine();
    if (keyButton("KABINA", m_sim.cabLight(), 0.f)) m_commands.push(next, 0, SetCabLightsCommand{m_sim.instrumentLight(), !m_sim.cabLight()});
    ImGui::SameLine();
    keyButton("SYRENA N", (m_sim.hornTones() & 1) != 0, 0.f);
    m_panelHorn = ImGui::IsItemActive();
    ImGui::SameLine();
    keyButton("SYRENA W", (m_sim.hornTones() & 2) != 0, 0.f);
    m_panelHornHigh = ImGui::IsItemActive();

    drawDieselPanel(train);

    // Lamps: one key each, end 1 then end 2; white L P G (headlamps), red L P (end signals).
    const te::u16 mask = m_sim.lightMask();
    auto lamp = [&](const char* text, int bit, int tone) {
        ImGui::PushID(bit);
        const bool on = (mask >> bit & 1u) != 0;
        if (keyButton(text, on, 22.f, tone)) m_commands.push(next, 0, SetLightsCommand{static_cast<te::u16>(mask ^ (1u << bit))});
        ImGui::PopID();
        ImGui::SameLine();
    };
    for (int end = 0; end < 2; ++end) {
        label(end == 0 ? "Kab. 1" : "Kab. 2");
        lamp("L", end * 3 + 0, 1);
        lamp("G", end * 3 + 2, 1);
        lamp("P", end * 3 + 1, 1);
        ImGui::Dummy({6.f, 0.f});
        ImGui::SameLine();
        lamp("L", 6 + end * 3 + 0, 2);
        lamp("P", 6 + end * 3 + 1, 2);
        if (end == 0) {
            ImGui::Dummy({6.f, 0.f});
            ImGui::SameLine();
            if (keyButton("0", mask == kLightsOff, 22.f)) m_commands.push(next, 0, SetLightsCommand{kLightsOff});
            ImGui::SameLine();
            if (keyButton("Pc1", mask == kLightsDrive, 0.f)) m_commands.push(next, 0, SetLightsCommand{kLightsDrive});
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }

    const te::dyn::AirState& air = cab->air;
    ImGui::TextDisabled("ZG %.2f%s  PG %.2f  CH %.2f bar", air.main, air.compressorOn ? "*" : "", air.pipe, air.brakeCylinder());
    ImGui::End();
}

void App::drawMinimap() {
    if (m_mapMode == 0 || m_options.hideUi || fullScreenTool()) return;
    const bool full = m_mapMode == 2;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float size = full ? std::max(280.f, std::min(display.x, display.y) - 90.f) : 280.f;
    if (full) {
        ImGui::SetNextWindowPos({(display.x - size) * 0.5f, (display.y - size - 40.f) * 0.5f}, ImGuiCond_Always);
    } else {
        ImGui::SetNextWindowPos({display.x - size - 10.f, display.y - size - 50.f}, ImGuiCond_Always);
    }
    constexpr float kHeader = 40.f;
    ImGui::SetNextWindowSize({size, size + kHeader}, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(11, 30, 58, full ? 240 : 225));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::kPoster);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 214, 40, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.f);
    const bool open = ImGui::Begin(full ? "##map_full" : "##map_mini", nullptr,
                                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(4);
    if (!open) {
        ImGui::End();
        return;
    }
    double& range = full ? m_fullMapRange : m_minimapRange;
    glm::dvec2& pan = full ? m_fullMapPan : m_minimapPan;
    {
        ImDrawList* hd = ImGui::GetWindowDrawList();
        const ImVec2 w0 = ImGui::GetWindowPos();
        hd->AddRectFilled(w0, {w0.x + 5.f, w0.y + kHeader}, ui::kPoster);
        ImGui::SetCursorPos({16.f, 7.f});
        ui::display("Mapa", 24.f, ui::kSignWhite);
        const std::string scaleText = range * 2.0 >= 1000.0 ? std::format("{:.1f} km", range * 2.0 / 1000.0) : std::format("{:.0f} m", range * 2.0);
        ImGui::SameLine(0.f, 14.f);
        ImGui::SetCursorPosY(12.f);
        ImGui::PushStyleColor(ImGuiCol_Text, ui::kConcrete);
        ImGui::TextUnformatted(scaleText.c_str());
        ImGui::PopStyleColor();
        ImGui::PushFont(ui::displayFont(), 20.f);
        const float bw = 32.f, bh = 32.f;
        auto mapButton = [&](const char* text, float width) {
            const bool hot = ImGui::IsMouseHoveringRect(ImGui::GetCursorScreenPos(), {ImGui::GetCursorScreenPos().x + width, ImGui::GetCursorScreenPos().y + bh});
            ImGui::PushStyleColor(ImGuiCol_Text, hot ? ui::kNavy : ui::kSignWhite);
            const bool clicked = ImGui::Button(text, {width, bh});
            ImGui::PopStyleColor();
            if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            return clicked;
        };
        const float recenterW = ImGui::CalcTextSize(full ? "Stacja" : "Pociąg").x + 20.f;
        ImGui::SetCursorPos({size - 2.f * bw - recenterW - 12.f, 4.f});
        if (mapButton(full ? "Stacja" : "Pociąg", recenterW)) pan = glm::dvec2(0.0);
        ImGui::SameLine(0.f, 2.f);
        if (mapButton("+", bw)) range = std::max(50.0, range / 1.5);
        ImGui::SameLine(0.f, 2.f);
        if (mapButton("-", bw)) range = std::min(20000.0, range * 1.5);
        ImGui::PopFont();
        ImGui::SetCursorPos({0.f, kHeader});
    }

    const te::rail::TrackNetwork& track = m_sim.track();
    const te::dyn::TrainVehicle* cab = m_sim.trains().findVehicle(m_sim.cabVehicle());
    // Free camera: map follows the camera. Following the train: map follows the driven loco.
    const bool onLoco = m_followTrain && cab;
    const glm::dvec3 c3 = onLoco ? track.worldPosition(cab->pos) : m_camera.position;
    const glm::dvec2 player{c3.x, c3.z};
    // Full map: the whole station, centred on the track.
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    {
        // Drag with the left mouse button to pan, wheel to zoom; the button above recentres.
        const ImVec2 availPan = ImGui::GetContentRegionAvail();
        const float sidePan = std::min(availPan.x, availPan.y);
        ImGui::InvisibleButton("##mapdrag", {sidePan, sidePan});
        const double perPixel = range / (sidePan * 0.5);
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.f)) {
            const ImVec2 d = ImGui::GetIO().MouseDelta;
            pan -= glm::dvec2(d.x, d.y) * perPixel;
        }
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.f) {
            range = std::clamp(range * (ImGui::GetIO().MouseWheel > 0.f ? 1.0 / 1.25 : 1.25), 50.0, 20000.0);
        }
        ImGui::SetCursorScreenPos(p0);
    }
    const glm::dvec2 center = (full ? m_mapCenter : player) + pan;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float side = std::min(avail.x, avail.y);
    const ImVec2 mid{p0.x + side * 0.5f, p0.y + side * 0.5f};
    const double scale = side * 0.5 / range;
    auto toScreen = [&](glm::dvec2 w) {
        return ImVec2{mid.x + static_cast<float>((w.x - center.x) * scale), mid.y + static_cast<float>((w.y - center.y) * scale)};
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(p0, {p0.x + side, p0.y + side}, true);
    dl->AddRectFilled(p0, {p0.x + side, p0.y + side}, IM_COL32(8, 22, 44, 255));

    // Track: segments whose bounds touch the view.
    const double reach = range * 1.5;
    for (std::size_t sIdx = 0; sIdx < m_minimapLines.size(); ++sIdx) {
        const auto& line = m_minimapLines[sIdx];
        if (line.empty()) continue;
        bool near = false;
        for (const glm::dvec2& p : line) {
            if (std::abs(p.x - center.x) < reach && std::abs(p.y - center.y) < reach) {
                near = true;
                break;
            }
        }
        if (!near) continue;
        const bool standard = sIdx < track.segments().size() && track.segment(static_cast<te::rail::SegmentId>(sIdx)).gauge > 1.2;
        const ImU32 col = standard ? IM_COL32(154, 160, 166, 255) : IM_COL32(200, 170, 110, 255);
        for (std::size_t i = 0; i + 1 < line.size(); ++i) dl->AddLine(toScreen(line[i]), toScreen(line[i + 1]), col, 2.f);
    }
    // Switches: dot at the points (yellow = diverging), number when zoomed in.
    char buf[16];
    for (const te::rail::TrackNode& n : track.nodes()) {
        if (n.kind != te::rail::NodeKind::Switch) continue;
        const glm::dvec3 w = track.endPosition(n.ends[0]);
        const ImVec2 s = toScreen({w.x, w.z});
        const bool diverging = n.state == te::rail::SwitchState::Diverging;
        dl->AddCircleFilled(s, 3.f, diverging ? ui::kPoster : IM_COL32(120, 200, 140, 255));
        if (n.number != 0 && range <= (full ? 150.0 : 300.0)) {
            std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(n.number));
            dl->AddText({s.x + 4.f, s.y - 14.f}, IM_COL32(230, 230, 230, 255), buf);
        }
    }
    // Trains: each vehicle as a thick bar along its length.
    const te::dyn::Train* mine = cab ? m_sim.trains().findTrain(cab->id) : nullptr;
    for (const te::dyn::Train& t : m_sim.trains().trains()) {
        for (const te::dyn::TrainVehicle& v : t.vehicles) {
            const double half = v.def.length * 0.5 - 0.3;
            const glm::dvec3 a = track.worldPosition(track.advance(v.pos, half).position);
            const glm::dvec3 b = track.worldPosition(track.advance(v.pos, -half).position);
            const ImU32 col = v.def.powered() ? ui::kPoster : &t == mine ? ui::kSignWhite : IM_COL32(120, 130, 145, 255);
            dl->AddLine(toScreen({a.x, a.z}), toScreen({b.x, b.z}), col, std::max(3.f, static_cast<float>(2.5 * scale)));
        }
    }
    // Player marker: the camera (free) or the driven loco, pointing where it faces.
    glm::vec3 f = m_camera.forward();
    if (onLoco) f = glm::vec3(track.facing(cab->pos) * (cab->reversed ? -1.0 : 1.0));
    const ImVec2 cam = toScreen(player);
    const glm::vec2 d = glm::length(glm::vec2(f.x, f.z)) > 1e-3f ? glm::normalize(glm::vec2(f.x, f.z)) : glm::vec2(0, -1);
    dl->AddTriangleFilled({cam.x + d.x * 10.f, cam.y + d.y * 10.f}, {cam.x - d.x * 4.f - d.y * 5.f, cam.y - d.y * 4.f + d.x * 5.f},
                          {cam.x - d.x * 4.f + d.y * 5.f, cam.y - d.y * 4.f - d.x * 5.f}, IM_COL32(255, 255, 255, 220));
    dl->AddText(ui::displayFont(), 18.f, {p0.x + 8.f, p0.y + 6.f}, ui::kConcrete, "N");
    dl->PopClipRect();
    ImGui::End();
}

void App::rebuildTrackLabels() {
    using namespace te::rail;
    const TrackNetwork& track = m_sim.track();
    m_trackLabels.clear();
    m_bufferStops.clear();
    std::vector<bool> seen(track.segments().size(), false);
    for (SegmentId id = 0; id < track.segments().size(); ++id) {
        const TrackSegment& seg = track.segment(id);
        const double len = seg.curve.length();
        // Dimensions: length and radius of every segment.
        const double r = seg.curve.isStraight() ? 0.0 : curveRadiusAt(seg.curve, len * 0.5);
        TrackLabel dim;
        dim.kind = TrackLabel::Dimension;
        dim.a = seg.curve.position(len * 0.5);
        dim.b.x = len;
        dim.text = r > 0.0 && r < 5000.0 ? std::format("{:.1f} m  R {:.0f}", len, r) : std::format("{:.1f} m", len);
        m_trackLabels.push_back(std::move(dim));
        // Buffer stops: a red block across the track end.
        for (const End e : {End::Start, End::Finish}) {
            if (!seg.bufferStop[static_cast<std::size_t>(e)]) continue;
            const glm::dvec3 out = outwardDirection(seg, e);
            te::render::Instance inst;
            inst.position = track.endPosition({id, e}) + out * 0.6 + glm::dvec3(0.0, 0.55, 0.0);
            inst.rotation = glm::quatLookAt(-glm::vec3(out), glm::vec3(0, 1, 0));
            inst.scale = {static_cast<float>(seg.gauge + 1.4), 1.1f, 1.2f};
            inst.color = rgba(190, 40, 35);
            m_bufferStops.push_back(inst);
        }
        // Track numbers with total and useful length, once per station track.
        if (seen[id] || seg.number == 0) continue;
        const auto run = track.trackRun(id);
        double total = 0.0;
        for (const SegmentId s : run) {
            seen[s] = true;
            total += track.segment(s).curve.length();
        }
        double walk = total * 0.5;
        glm::dvec3 mid = seg.curve.position(len * 0.5);
        for (const SegmentId s : run) {
            const double l = track.segment(s).curve.length();
            if (walk <= l) {
                mid = track.segment(s).curve.position(walk);
                break;
            }
            walk -= l;
        }
        const TrackLengths lengths = trackLengths(track, run);
        TrackLabel num;
        num.kind = TrackLabel::Number;
        num.a = mid;
        num.text = std::format("{}", seg.number);
        num.detail = std::format("tor {}: {:.0f} m, uzyteczna {:.0f} m", seg.number, lengths.total, lengths.useful);
        m_trackLabels.push_back(std::move(num));
    }
    for (NodeId n = 0; n < track.nodes().size(); ++n) {
        if (const auto fp = foulingPoint(track, n)) {
            TrackLabel l;
            l.kind = TrackLabel::Fouling;
            l.a = fp->straight;
            l.b = fp->diverging;
            l.text = std::format("ukres {:.1f} m", fp->distance);
            m_trackLabels.push_back(std::move(l));
        }
    }
}

void App::drawWorldLabels() {
    // Screen-space text anchored to world points (series on loco sides, switch numbers).
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0.f || screen.y <= 0.f) return;
    const glm::mat4 viewProj = m_camera.projection(screen.x / screen.y) * m_camera.viewRotation();
    const double pixelsPerMeterAt1 = screen.y / (2.0 * std::tan(m_camera.fovY * 0.5));
    // Pixels per metre at distance `dist` (constant in the 2D plan view).
    auto perMeter = [&](double dist) {
        return m_camera.orthoHeight > 0.f ? screen.y / static_cast<double>(m_camera.orthoHeight) : pixelsPerMeterAt1 / dist;
    };
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* font = ImGui::GetFont();
    auto project = [&](const glm::dvec3& p, ImVec2& out, double& dist) {
        const glm::dvec3 rel = p - m_camera.position;
        dist = glm::length(rel);
        const glm::vec4 clip = viewProj * glm::vec4(glm::vec3(rel), 1.f);
        if (clip.w <= 0.01f) return false;
        out = {(clip.x / clip.w * 0.5f + 0.5f) * screen.x, (0.5f - clip.y / clip.w * 0.5f) * screen.y};
        return out.x > -100.f && out.y > -50.f && out.x < screen.x + 100.f && out.y < screen.y + 50.f;
    };
    auto text = [&](ImVec2 at, float size, const char* s, ImU32 color, ImU32 back) {
        const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.f, s);
        const ImVec2 p0{at.x - ts.x * 0.5f, at.y - ts.y * 0.5f};
        if (back) dl->AddRectFilled({p0.x - 3, p0.y - 1}, {p0.x + ts.x + 3, p0.y + ts.y + 1}, back, 3.f);
        dl->AddText(font, size, p0, color, s);
    };
    // Loco series on both sides of the body, when that side faces the camera.
    for (const BodyPose& b : m_bodies) {
        if (!m_showDebugObjects || b.def->label.empty()) continue;
        const glm::dvec3 side = glm::normalize(glm::cross(b.dir, glm::dvec3(0, 1, 0)));
        for (const double s : {1.0, -1.0}) {
            const glm::dvec3 p = b.center + side * (s * (b.def->width * 0.5 + 0.02));
            if (glm::dot(side * s, m_camera.position - p) <= 0.0) continue;
            ImVec2 at;
            double dist;
            if (!project(p, at, dist) || dist > 400.0) continue;
            const float size = static_cast<float>(std::min(72.0, 0.7 * perMeter(dist)));
            if (size < 7.f) continue;
            text(at, size, b.def->label.c_str(), IM_COL32(255, 255, 240, 255), 0);
        }
    }
    // Switch numbers above the points, track numbers: always in the editor, in play mode toggled with N.
    const bool numbers = m_editorActive || m_showTrackLabels;
    const te::rail::TrackNetwork& track = m_sim.track();
    char buf[16];
    for (const te::rail::TrackNode& n : track.nodes()) {
        if (!numbers) break;
        if (n.kind != te::rail::NodeKind::Switch || n.number == 0) continue;
        ImVec2 at;
        double dist;
        if (!project(track.endPosition(n.ends[0]) + glm::dvec3(0.0, 2.5, 0.0), at, dist) || dist > 1500.0) continue;
        const float size = static_cast<float>(std::clamp(1.5 * perMeter(dist), 12.0, 40.0));
        std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(n.number));
        const bool diverging = n.state == te::rail::SwitchState::Diverging;
        text(at, size, buf, diverging ? IM_COL32(255, 220, 60, 255) : IM_COL32(255, 255, 255, 255),
             IM_COL32(20, 20, 30, 170));
    }
    // Signal box name plates above the roofs.
    for (const te::world::SignalBox& b : m_scenery.signalBoxes) {
        if (!m_showSignalBoxes) break;
        ImVec2 at;
        double dist;
        if (!project({b.x, terrainY(b.x, b.z) + b.top + 1.4, b.z}, at, dist) || dist > 700.0) continue;
        const float size = static_cast<float>(std::clamp(1.6 * perMeter(dist), 11.0, 34.0));
        text(at, size, b.name.c_str(), IM_COL32(255, 255, 255, 255), IM_COL32(18, 48, 90, 235));
    }
    // Connector directions at their outer track ends (editor).
    for (const te::world::Connector& c : m_connectors) {
        if (!m_editorActive || c.ends[0].segment >= track.segments().size()) continue;
        glm::dvec3 p = track.endPosition(c.ends[0]);
        if (c.tracks == 2 && c.ends[1].segment < track.segments().size()) p = (p + track.endPosition(c.ends[1])) * 0.5;
        ImVec2 at;
        double dist;
        if (!project(p + glm::dvec3(0.0, 4.0, 0.0), at, dist) || dist > 3000.0) continue;
        const std::string label = "-> " + c.name;
        text(at, 18.f, label.c_str(), IM_COL32(20, 20, 30, 255), IM_COL32(255, 210, 80, 230));
    }
    // Track numbers, dimensions and fouling points (editor).
    for (const TrackLabel& l : m_trackLabels) {
        const bool show = (l.kind == TrackLabel::Number && numbers) || (m_editorActive && ((l.kind == TrackLabel::Dimension && m_showDimensions) ||
                                                                             (l.kind == TrackLabel::Fouling && m_showFouling)));
        if (!show) continue;
        ImVec2 at;
        double dist;
        const glm::dvec3 p = (l.kind == TrackLabel::Fouling ? (l.a + l.b) * 0.5 : l.a) + glm::dvec3(0.0, 1.0, 0.0);
        if (!project(p, at, dist) || dist > 2000.0) continue;
        const double px = perMeter(dist);
        if (l.kind == TrackLabel::Number) {
            const float size = static_cast<float>(std::clamp(2.0 * px, 13.0, 40.0));
            text(at, size, l.text.c_str(), IM_COL32(20, 20, 30, 255), IM_COL32(255, 255, 255, 220));
            if (m_editorActive && px > 1.5) {
                text({at.x, at.y + size}, 13.f, l.detail.c_str(), IM_COL32(255, 255, 255, 255), IM_COL32(20, 20, 30, 170));
            }
        } else if (l.kind == TrackLabel::Dimension ? l.b.x * px > 110.0 : px > 1.5) {
            text(at, 13.f, l.text.c_str(), l.kind == TrackLabel::Fouling ? IM_COL32(255, 120, 110, 255) : IM_COL32(180, 230, 255, 255),
                 IM_COL32(20, 20, 30, 150));
        }
    }
    // Track centre distance at the cursor (editor dimensions).
    if (m_editorActive && m_showDimensions && m_cursorWorld) {
        if (const auto hit = track.nearest(*m_cursorWorld, 5.0)) {
            const glm::dvec3 p = track.segment(hit->segment).curve.position(hit->s);
            double best = 1e9;
            for (te::rail::SegmentId id = 0; id < track.segments().size(); ++id) {
                if (id == hit->segment) continue;
                if (const auto c = te::rail::closestPoint(track.segment(id).curve, p, 30.0)) {
                    if (c->distance > 0.5) best = std::min(best, c->distance);
                }
            }
            ImVec2 at;
            double dist;
            if (best < 1e8 && project(p + glm::dvec3(0.0, 1.0, 0.0), at, dist)) {
                std::snprintf(buf, sizeof(buf), "%.2f m", best);
                text({at.x, at.y - 24.f}, 15.f, buf, IM_COL32(255, 240, 120, 255), IM_COL32(20, 20, 30, 200));
            }
        }
    }
}

namespace {
struct ToolInfo {
    const char* key;
    const char* name;
};
constexpr ToolInfo kEditorTools[] = {{"1", "Tor"},        {"2", "Rozjazd"}, {"3", "Usuń"},    {"4", "Profil"},  {"5", "Peron"},
                                     {"6", "Równoległy"}, {"7", "Zaznacz"}, {"8", "Numery"},  {"9", "Uchwyty"}, {"0", "Detale"},
                                     {"-", "Zieleń"},     {"=", "Płoty"},   {"\\", "Miarka"}, {"'", "Budynki"}, {";", "Złącza"},
                                     {"/", "Malowanie"}};
constexpr float kToolPanelWidth = 380.f;
constexpr float kEditorWindowWidth = 460.f;
} // namespace

void App::drawEditorToolbar() {
    if (!m_editorActive || fullScreenTool()) return;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float left = m_options.editorApp ? kEditorWindowWidth : 0.f;
    const float right = screen.x - kToolPanelWidth - 8.f;
    constexpr int kPerRow = 8;
    const float tileW = std::clamp((right - left - 40.f) / kPerRow, 64.f, 92.f);
    const float tileH = 52.f;
    const float width = tileW * kPerRow + 16.f;
    ImGui::SetNextWindowPos({left + std::max(8.f, (right - left - width) * 0.5f), 8.f});
    ImGui::SetNextWindowSize({width, tileH * 2.f + 16.f});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(11, 30, 58, 235));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.f, 8.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    if (ImGui::Begin("##editor_toolbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < 16; ++i) {
            if (i % kPerRow != 0) ImGui::SameLine();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##tool", {tileW, tileH})) m_editor.setTool(static_cast<EditorTool>(i));
            ImGui::PopID();
            const bool on = static_cast<int>(m_editor.tool()) == i;
            const bool hot = ImGui::IsItemHovered();
            const ImVec2 q{p.x + tileW, p.y + tileH};
            if (on) dl->AddRectFilled(p, q, ui::kPoster);
            else if (hot) dl->AddRectFilled(p, q, IM_COL32(244, 244, 239, 30));
            dl->AddRect(p, q, IM_COL32(11, 30, 58, 255), 0.f, 1.f);
            dl->AddText(ui::displayFont(), 15.f, {p.x + 6.f, p.y + 4.f}, on ? IM_COL32(18, 48, 90, 170) : ui::kConcrete, kEditorTools[i].key);
            const float fs = 17.f;
            const ImVec2 t = ui::displayFont()->CalcTextSizeA(fs, FLT_MAX, 0.f, kEditorTools[i].name);
            dl->AddText(ui::displayFont(), fs, {p.x + std::max(4.f, (tileW - t.x) * 0.5f), p.y + tileH - t.y - 7.f}, on ? ui::kNavy : ui::kSignWhite,
                        kEditorTools[i].name);
            if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

void App::drawToolPanel() {
    if (!m_editorActive || fullScreenTool()) return;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({screen.x - kToolPanelWidth - 8.f, 8.f});
    ImGui::SetNextWindowSizeConstraints({kToolPanelWidth, 0.f}, {kToolPanelWidth, screen.y * 0.7f});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(11, 30, 58, 235));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16.f, 14.f});
    if (ImGui::Begin("##editor_tool", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                                   ImGuiWindowFlags_AlwaysAutoResize)) {
        ui::display(kEditorTools[static_cast<int>(m_editor.tool())].name, 30.f, ui::kPoster);
        ImGui::Dummy({0.f, 4.f});
        drawToolOptions();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void App::drawEditorPanel() {
    ImGui::SeparatorText("Editor (Tab exits)");
    bool plan = m_planView;
    if (ImGui::Checkbox("2D plan view (F2)", &plan)) setPlanView(plan);
    ImGui::Checkbox("Dimensions", &m_showDimensions);
    ImGui::SameLine(190.f);
    ImGui::Checkbox("Fouling points", &m_showFouling);
    drawEditorFiles();
}

void App::drawToolOptions() {
    if (m_editor.tool() == EditorTool::Switch) {
        bool reverse = m_editor.reverse();
        if (ImGui::Checkbox("Reverse (R)", &reverse)) m_editor.toggleReverse();
    }
    ImGui::TextWrapped("%s", m_editor.tool() == EditorTool::Lay
                               ? "LMB: start / place, Shift: straight, Esc: stop chain, end cross = connect"
                               : "LMB on a track");
    if (auto cmd = m_editor.drawPanel(m_sim.track())) {
        m_commands.push(m_sim.currentTick() + 1, 0, *cmd);
    }
    if (auto t = m_editor.takeTurnoutToSave()) saveUserTurnout(*t);
    if (auto c = m_editor.takeConnectorToAdd()) {
        const std::string bad = te::world::validateConnector(m_sim.track(), *c);
        if (bad.empty()) {
            m_connectors.push_back(std::move(*c));
            m_sceneryVisuals.rebuild(*m_renderer, m_scenery, m_sim.track(), m_connectors, m_assetsDir);
            m_zoneVersionSeen = 0;
            m_connectorMessage = "connector added (saved with the station)";
        } else {
            m_connectorMessage = bad;
        }
    }
    if (m_editor.tool() == EditorTool::Connectors) {
        int remove = -1;
        for (std::size_t i = 0; i < m_connectors.size(); ++i) {
            const te::world::Connector& c = m_connectors[i];
            const std::string bad = te::world::validateConnector(m_sim.track(), c);
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::SmallButton("delete")) remove = static_cast<int>(i);
            ImGui::PopID();
            ImGui::SameLine();
            ImGui::Text("%s (%d track%s)%s", c.name.c_str(), c.tracks, c.tracks == 2 ? "s" : "", bad.empty() ? "" : "  NOT VALID");
            if (!bad.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", bad.c_str());
        }
        if (remove >= 0) {
            m_connectors.erase(m_connectors.begin() + remove);
            m_sceneryVisuals.rebuild(*m_renderer, m_scenery, m_sim.track(), m_connectors, m_assetsDir);
            m_zoneVersionSeen = 0;
            m_connectorMessage = "connector deleted";
        }
        if (!m_connectorMessage.empty()) ImGui::TextWrapped("%s", m_connectorMessage.c_str());
    }
    if (!m_editor.status().empty()) ImGui::TextUnformatted(m_editor.status().c_str());
    if (!m_sim.lastEditError().empty()) ImGui::TextColored({1, 0.4f, 0.3f, 1}, "%s", m_sim.lastEditError().c_str());
    const te::TickIndex nextTick = m_sim.currentTick() + 1;
    ImGui::BeginDisabled(!m_sim.canUndo());
    if (ImGui::Button("Undo (Ctrl+Z)")) m_commands.push(nextTick, 0, EditUndoCommand{});
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!m_sim.canRedo());
    if (ImGui::Button("Redo (Ctrl+Y)")) m_commands.push(nextTick, 0, EditRedoCommand{});
    ImGui::EndDisabled();
}

void App::drawEditorFiles() {
    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputText("##map", m_mapPathBuf.data(), m_mapPathBuf.size());
    if (ImGui::Button("Save")) saveMap(resolveMapPath(m_mapPathBuf.data()));
    ImGui::SameLine();
    if (ImGui::Button("Load")) loadMap(resolveMapPath(m_mapPathBuf.data()));
    ImGui::SameLine();
    if (ImGui::Button("Demo loop")) {
        te::rail::TrackNetwork demo;
        const te::rail::TrackPosition start = buildDemoTrack(demo);
        m_sim.resetTrack(std::move(demo), start);
        m_sim.resetProps({});
        m_sim.resetZones({});
        m_sim.resetFences({});
        m_stationPath.clear();
        setScenery({}, {});
    }
    ImGui::SeparatorText("Stations");
    if (ImGui::Button("Wybierz stację…", {-1.f, 34.f})) m_stationPickerOpen = true;
    if (m_options.editorApp) {
        if (ImGui::Button("New station from OSM...")) m_generator.open();
        ImGui::SameLine();
        if (ImGui::Button("World creator...")) m_worldCreator.open();
    }
    if (!m_stationPath.empty()) {
        if (ImGui::Button("Save station (.stn)")) saveStation();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_stationPath.string().c_str());
    }
    if (!m_mapMessage.empty()) ImGui::TextWrapped("%s", m_mapMessage.c_str());
    if (m_trackErrors.empty()) {
        ImGui::TextColored({0.4f, 1, 0.4f, 1}, "Track valid");
    } else {
        for (const std::string& e : m_trackErrors) ImGui::TextColored({1, 0.6f, 0.2f, 1}, "%s", e.c_str());
    }
    drawStationPicker();
}

void App::drawStationPicker() {
    if (!m_stationPickerOpen) return;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    fg->AddRectFilled({0.f, 0.f}, screen, IM_COL32(4, 10, 22, 205));
    const float w = std::min(1040.f, screen.x * 0.8f), h = std::min(680.f, screen.y * 0.8f);
    ImGui::SetNextWindowPos({screen.x * 0.5f, screen.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kNavyDeep);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28.f, 22.f});
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;
    bool close = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (ImGui::Begin("##station_picker", nullptr, kFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        dl->AddText(ui::displayFont(), 38.f, origin, ui::kSignWhite, "Wybierz stację");
        dl->AddText(ui::textFont(), 18.f, {origin.x, origin.y + 48.f}, ui::kConcrete, "Kliknij kafelek, żeby wczytać stację do edytora. Esc zamyka.");
        dl->AddRectFilled({origin.x, origin.y + 78.f}, {origin.x + w - 56.f, origin.y + 81.f}, ui::kPoster);
        ImGui::SetCursorScreenPos({origin.x, origin.y + 98.f});
        ImGui::BeginChild("##picker_list", {0.f, 0.f}, false);
        const float cardW = 300.f, cardH = 112.f, gap = 18.f;
        const float areaW = ImGui::GetContentRegionAvail().x;
        const int perRow = std::max(1, static_cast<int>((areaW + gap) / (cardW + gap)));
        auto cards = [&](const char* heading, const std::vector<std::pair<std::string, std::string>>& items, bool world) {
            if (items.empty()) return;
            ImGui::TextColored({0.95f, 0.76f, 0.0f, 1.f}, "%s", heading);
            ImGui::Dummy({0.f, 6.f});
            int n = 0;
            for (const auto& [stem, title] : items) {
                if (n % perRow != 0) ImGui::SameLine(0.f, gap);
                ImGui::PushID(stem.c_str());
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##card", {cardW, cardH});
                const bool hot = ImGui::IsItemHovered();
                if (ImGui::IsItemClicked()) {
                    if (world) buildWorld(stem);
                    else buildStation(stem);
                    close = true;
                }
                ImDrawList* cd = ImGui::GetWindowDrawList();
                const ImVec2 q{p.x + cardW, p.y + cardH};
                cd->AddRectFilled({p.x + 3.f, p.y + 5.f}, {q.x + 3.f, q.y + 5.f}, IM_COL32(0, 0, 0, 110), 4.f);
                cd->AddRectFilled(p, q, hot ? IM_COL32(28, 72, 130, 255) : ui::kNavy, 4.f);
                cd->AddRect({p.x + 7.f, p.y + 7.f}, {q.x - 7.f, q.y - 7.f}, hot ? ui::kPoster : ui::kSignWhite, 0.f, 2.f);
                const float fs = title.size() > 16 ? 24.f : 30.f;
                const ImVec2 ts = ui::displayFont()->CalcTextSizeA(fs, FLT_MAX, 0.f, title.c_str());
                cd->AddText(ui::displayFont(), fs, {p.x + (cardW - ts.x) * 0.5f, p.y + cardH * 0.5f - ts.y * 0.62f}, ui::kSignWhite, title.c_str());
                const char* sub = world ? "świat (kilka stacji)" : "stacja";
                const ImVec2 ss = ui::textFont()->CalcTextSizeA(15.f, FLT_MAX, 0.f, sub);
                cd->AddText(ui::textFont(), 15.f, {p.x + (cardW - ss.x) * 0.5f, q.y - 34.f}, hot ? ui::kPoster : ui::kConcrete, sub);
                ImGui::PopID();
                ++n;
            }
            ImGui::Dummy({0.f, 18.f});
        };
        std::vector<std::pair<std::string, std::string>> stations, worlds;
        for (const StationEntry& s : m_stations) stations.emplace_back(s.first, s.second);
        for (const auto& [stem, path] : m_worldFiles) worlds.emplace_back(stem, worldTitle(stem));
        cards("STACJE", stations, false);
        cards("ŚWIATY", worlds, true);
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (close) m_stationPickerOpen = false;
}

void App::updateStats(double frameSeconds, double tickMs, te::u32 ticks) {
    m_frameTimes[m_frameTimeIndex] = static_cast<float>(frameSeconds * 1000.0);
    m_frameTimeIndex = (m_frameTimeIndex + 1) % m_frameTimes.size();
    m_statAccum += frameSeconds;
    ++m_statFrames;
    m_statTicks += static_cast<int>(ticks);
    m_statTickMs += tickMs;
    if (m_statAccum >= 1.0) {
        m_fps = m_statFrames / m_statAccum;
        m_tps = m_statTicks / m_statAccum;
        m_avgTickMs = m_statTicks > 0 ? m_statTickMs / m_statTicks : 0.0;
        m_statAccum = 0.0;
        m_statFrames = m_statTicks = 0;
        m_statTickMs = 0.0;
    }
}

void App::drawDebugPanel() {
    if (!m_showDebugPanel) {
        return;
    }
    ImGui::SetNextWindowPos({m_options.editorApp ? 530.f : 10.f, 10.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({520.f, 480.f}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Debug (F1)");
    ImGui::Text("FPS: %.1f   TPS: %.1f   tick: %.3f ms   render CPU: %.2f ms", m_fps, m_tps, m_avgTickMs,
                m_renderCpuMs);
    ImGui::PlotLines("frame ms", m_frameTimes.data(), static_cast<int>(m_frameTimes.size()),
                     static_cast<int>(m_frameTimeIndex), nullptr, 0.f, 40.f, {0, 60});
    bool vsync = m_window->vsync();
    if (ImGui::Checkbox("VSync (V)", &vsync)) {
        m_window->setVsync(vsync);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Track / switch numbers (N)", &m_showTrackLabels);
    ImGui::Checkbox("Signal box labels", &m_showSignalBoxes);
    ImGui::SameLine();
    ImGui::Checkbox("Show debug objects", &m_showDebugObjects);
    if (ImGui::SliderInt("Limit FPS (0 = brak)", &m_fpsLimit, 0, 500)) m_settingsSaveAt = te::nowSeconds() + 1.0;
    if (ImGui::CollapsingHeader("Pomiar (ms na klatke)")) {
        double sum = 0.0;
        for (const ProfileSection& p : m_profile) {
            ImGui::Text("%-32s %6.2f", p.name, p.shown);
            sum += p.shown;
        }
        ImGui::Text("%-32s %6.2f", "razem", sum);
    }
    if (ImGui::CollapsingHeader("Dym")) {
        SmokeSettings& s = m_smokeSettings;
        ImGui::SliderFloat("gestosc", &s.density, 0.f, 4.f);
        ImGui::SliderFloat("krycie", &s.opacity, 0.f, 1.f);
        ImGui::SliderFloat("wielkosc", &s.size, 0.2f, 4.f);
        ImGui::SliderFloat("czern", &s.darkness, 0.3f, 4.f);
        ImGui::SliderFloat("wznoszenie", &s.rise, 0.f, 3.f);
        ImGui::SliderFloat("czas zycia", &s.life, 0.2f, 4.f);
        ImGui::SliderFloat("zimny dym", &s.cold, 0.f, 2.f);
        ImGui::Text("klebow: %zu, wiatr %.1f m/s", m_smoke.size(), glm::length(m_wind));
        if (ImGui::SmallButton("domyslne")) s = SmokeSettings{};
        if (ImGui::IsWindowFocused() && ImGui::GetIO().MouseDown[0]) m_settingsSaveAt = te::nowSeconds() + 1.0;
    }

    ImGui::SeparatorText("Render");
    const auto& rs = m_renderer->stats();
    ImGui::Text("draw calls %u   chunks %u / %u   instances %u   lines %u", rs.drawCalls, rs.chunksVisible,
                rs.chunksTotal, rs.instancesDrawn, rs.debugLines);
    const char* presets[] = {"Low", "Medium", "High", "Ultra"};
    int preset = static_cast<int>(m_renderer->quality().preset);
    if (ImGui::Combo("Quality", &preset, presets, 4)) {
        m_renderer->setQuality(te::render::QualitySettings::forPreset(static_cast<te::render::QualityPreset>(preset)));
    }
    te::render::LookSettings look = m_renderer->look();
    bool lookChanged = ImGui::SliderFloat("Exposure", &look.exposure, 0.3f, 2.f);
    lookChanged |= ImGui::SliderFloat("Saturation", &look.saturation, 0.f, 1.5f);
    lookChanged |= ImGui::SliderFloat("Sun", &look.sun, 0.f, 2.f);
    lookChanged |= ImGui::SliderFloat("Ambient", &look.ambient, 0.f, 2.f);
    lookChanged |= ImGui::SliderFloat("Haze", &look.haze, 0.f, 0.002f, "%.5f");
    lookChanged |= ImGui::SliderFloat("Bloom", &look.bloom, 0.f, 1.5f);
    lookChanged |= ImGui::SliderFloat("Bloom threshold", &look.bloomThreshold, 0.2f, 3.f);
    lookChanged |= ImGui::SliderFloat("Warmth", &look.warmth, 0.f, 1.f);
    lookChanged |= ImGui::SliderFloat("Color levels", &look.colorLevels, 0.f, 256.f, "%.0f");
    lookChanged |= ImGui::SliderFloat("Dither", &look.dither, 0.f, 2.f);
    lookChanged |= ImGui::Checkbox("Vertex snap (PS1)", &look.vertexSnap);
    lookChanged |= ImGui::Checkbox("Unfiltered textures (PS1)", &look.nearestTextures);
    lookChanged |= ImGui::Checkbox("Anti-aliasing (FXAA)", &look.fxaa);
    int lines = static_cast<int>(look.lines);
    if (ImGui::SliderInt("Render lines (0 = full)", &lines, 0, 1080)) {
        look.lines = static_cast<te::u32>(lines);
        lookChanged = true;
    }
    lookChanged |= ImGui::SliderFloat("Sun rays", &look.sunRays, 0.f, 2.f);
    if (lookChanged) {
        m_renderer->setLook(look);
        m_settingsSaveAt = te::nowSeconds() + 1.0;
    }
    if (ImGui::BeginCombo("Sky", m_sky >= 0 ? m_skies[static_cast<std::size_t>(m_sky)].name.c_str() : "gradient")) {
        if (ImGui::Selectable("gradient", m_sky < 0)) selectSky(-1);
        for (int i = 0; i < static_cast<int>(m_skies.size()); ++i) {
            if (ImGui::Selectable(m_skies[static_cast<std::size_t>(i)].name.c_str(), i == m_sky)) selectSky(i);
        }
        ImGui::EndCombo();
    }
    if (ImGui::SliderFloat("Sky turn", &m_options.skyTurn, -180.f, 180.f, "%.0f deg")) selectSky(m_sky);
    if (!rs.shaderError.empty()) {
        ImGui::TextColored({1, 0.3f, 0.3f, 1}, "Shader error: %s", rs.shaderError.c_str());
    }

    ImGui::SeparatorText("GPU");
    const auto& info = m_device->info();
    ImGui::TextUnformatted(info.renderer.c_str());
    const auto mem = m_device->memoryStats();
    ImGui::Text("ours: buffers %.1f MB, textures %.1f MB   transient %.2f / %.0f MB", mem.bufferBytes / 1048576.0,
                mem.textureBytes / 1048576.0, mem.transientBytesUsed / 1048576.0, mem.transientCapacity / 1048576.0);
    if (mem.driverFreeKb >= 0) {
        ImGui::Text("VRAM free: %lld / %lld MB", mem.driverFreeKb / 1024, info.vramTotalKb / 1024);
    }

    ImGui::Text("RAM (process): %.0f MB", static_cast<double>(te::platform::processMemoryBytes()) / 1048576.0);

    ImGui::SeparatorText("Camera (RMB look, WASD/QE, Shift, wheel = speed)");
    {
        float fov = glm::degrees(m_camera.fovY);
        if (ImGui::SliderFloat("FOV", &fov, 30.f, 110.f, "%.0f deg")) m_camera.fovY = glm::radians(fov);
    }
    ImGui::Text("pos %.2f  %.2f  %.2f   speed %.0f m/s", m_camera.position.x, m_camera.position.y, m_camera.position.z,
                m_cameraSpeed);
    if (ImGui::Button("Origin")) {
        setCameraPreset("origin");
    }
    ImGui::SameLine();
    if (ImGui::Button("Train (C)")) {
        setCameraPreset("train");
    }
    ImGui::SameLine();
    if (ImGui::Button("Station")) {
        setCameraPreset("station");
    }

    const DemoState& st = m_sim.state();
    const te::rail::TrackNetwork& track = m_sim.track();
    ImGui::SeparatorText("Track & train");
    ImGui::TextDisabled("Up/Down nastawnik, Left/Right kran maszynisty, [ ] kran pomocniczy, PgUp/PgDn nawrotnik, "
                        "Backspace nagle, O odluzniacz (trzymaj), X piasecznica (trzymaj). Numpad: 9/3 kran, 6 jazda, 7/1 pomocniczy, "
                        "4 odluzniacz, 0 piasecznica, +/- nastawnik");
    {
        static constexpr const char* kRail[] = {"sucha", "mokra", "liscie"};
        int rail = m_sim.railCondition();
        ImGui::SetNextItemWidth(110);
        if (ImGui::Combo("szyna", &rail, kRail, 3)) {
            m_commands.push(m_sim.currentTick() + 1, 0, SetRailConditionCommand{static_cast<te::u8>(rail)});
        }
        ImGui::SameLine();
    }
    const auto& ts = m_trackVisuals.stats();
    ImGui::Text("track: %zu segments, %zu nodes, %.0f m   visuals: %u meshes, %u sleepers, %u verts",
                track.segments().size(), track.nodes().size(), track.totalLength(), ts.meshes, ts.sleepers,
                ts.vertices);
    if (const auto& ss = m_sceneryVisuals.stats(); ss.meshes + ss.trees > 0) {
        ImGui::Text("scenery: %u meshes, %u triangles, %u trees, %zu connectors", ss.meshes, ss.triangles, ss.trees,
                    m_connectors.size());
    }
    if (m_sim.hasVehicle()) {
        const te::dyn::Train& train = m_sim.train();
        const te::dyn::TrainControls& c = train.controls;
        double tractive = 0.0, maxPull = 0.0, maxPush = 0.0;
        for (const auto& v : train.vehicles) tractive += v.tractiveForce;
        for (const auto& l : train.links) {
            maxPull = std::max(maxPull, l.force);
            maxPush = std::min(maxPush, l.force);
        }
        static constexpr const char* kRev[] = {"R (back)", "0", "F (fwd)"};
        const auto notches = valveNotches(cabValve(train));
        const char* valveName = notches.empty() ? "-" : notches[currentNotch(notches, c.air)].name;
        ImGui::Text("v = %.1f km/h   notch %d/%d   reverser %s%s%s", train.speed() * 3.6, c.notch, train.maxNotch(),
                    kRev[c.reverser + 1], st.paused ? "   [PAUSED]" : "", train.blocked ? "   [END OF TRACK]" : "");
        const te::dyn::AirState& a0 = train.vehicles.front().air;
        const te::dyn::AirState& an = train.vehicles.back().air;
        static constexpr const char* kValveType[] = {"brak", "Oerlikon FV4a", "Westinghouse W"};
        ImGui::Text("kran %s: %s   pomocniczy %d %%%s", kValveType[static_cast<int>(cabValve(train))], valveName,
                    static_cast<int>(std::lround(c.air.independent * 100.0)), c.air.releaser ? "   ODLUZNIACZ" : "");
        ImGui::Text("ZG %.2f%s  ZW %.2f  PG %.2f (koniec %.2f)  CH lok %.2f  CH ost %.2f  ZP ost %.2f bar", a0.main,
                    a0.compressorOn ? " (sprez.)" : "", a0.equalizing, a0.pipe, an.pipe, a0.brakeCylinder(),
                    an.cylinder, an.aux);
        bool slip = false, skid = false;
        for (const auto& v : train.vehicles) {
            slip = slip || v.slipping;
            skid = skid || v.skidding;
        }
        if (slip || skid || c.sand) {
            ImGui::TextColored({1.0f, 0.55f, 0.2f, 1.0f}, "%s%s%s", slip ? "POSLIZG KOL (zmniejsz nastawnik)   " : "",
                               skid ? "POSLIZG PRZY HAMOWANIU   " : "", c.sand ? "PIASEK" : "");
        }
        drawDieselPanel(train);
        ImGui::Text("%zu vehicles, %.0f t, %.0f m   traction %.1f kN   couplers: pull %.1f kN, push %.1f kN",
                    train.vehicles.size(), train.mass() / 1000.0, train.length(), tractive / 1000.0, maxPull / 1000.0,
                    -maxPush / 1000.0);
        if (ImGui::TreeNode("Sklad i sprzegi")) {
            for (std::size_t i = 0; i < train.vehicles.size(); ++i) {
                const te::dyn::TrainVehicle& v = train.vehicles[i];
                ImGui::PushID(static_cast<int>(v.id));
                const te::TickIndex next = m_sim.currentTick() + 1;
                auto cock = [&](const char* id, bool rear, bool open) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(open ? id : (std::string(id) + " zamk.").c_str())) {
                        m_commands.push(next, 0, CockCommand{v.id, rear, !open});
                    }
                };
                ImGui::Text("%2zu  %-26s %5.1f t  CH %.2f%s", i, v.def.name.c_str(), v.def.mass / 1000.0,
                            v.air.brakeCylinder(), v.id == train.cab ? "  [kabina]" : "");
                if (v.def.handBrakeForce > 0.0) {
                    ImGui::SameLine();
                    char hb[40];
                    std::snprintf(hb, sizeof(hb), "reczny %s %.0f%%###hb", v.handbrakeOn ? "ZAL" : "wyl",
                                  v.handbrake * 100.0);
                    if (ImGui::SmallButton(hb)) m_commands.push(next, 0, HandbrakeCommand{v.id, !v.handbrakeOn});
                }
                if (i == 0) cock("kurek przod", false, v.cockFront);
                if (i + 1 == train.vehicles.size()) cock("kurek tyl", true, v.cockRear);
                if (v.def.powered() && v.id != train.cab) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("przejmij")) m_commands.push(m_sim.currentTick() + 1, 0, TakeCabCommand{v.id});
                }
                if (i + 1 < train.vehicles.size()) {
                    const te::dyn::ChainLink& l = train.links[i];
                    ImGui::Text("     %s  luz %.0f mm  %.1f kN", l.coupled ? "=sprzegniety=" : "--styk--", l.gap * 1000.0,
                                l.force / 1000.0);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(l.coupled ? "rozprzegnij" : "sprzegnij")) {
                        m_commands.push(next, 0, CouplingCommand{v.id, !l.coupled});
                        if (m_audio) m_locoSound.coupling(*m_audio, true, !l.coupled, glm::vec3(m_sim.track().worldPosition(v.pos) - m_camera.position));
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(l.hoses ? "weze polaczone" : "weze rozlaczone")) {
                        m_commands.push(next, 0, HoseCommand{v.id, !l.hoses});
                        if (m_audio) m_locoSound.coupling(*m_audio, false, !l.hoses, glm::vec3(m_sim.track().worldPosition(v.pos) - m_camera.position));
                    }
                    const te::dyn::TrainVehicle& w = train.vehicles[i + 1];
                    cock("kurek A", true, v.cockRear);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(w.cockFront ? "kurek B" : "kurek B zamk.")) {
                        m_commands.push(next, 0, CockCommand{w.id, false, !w.cockFront});
                    }
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Inne sklady")) {
            for (const te::dyn::Train& other : m_sim.trains().trains()) {
                if (&other == &train) continue;
                const glm::dvec3 p = track.worldPosition(other.vehicles.front().pos);
                ImGui::Text("%zu poj., %.0f t, (%.0f, %.0f), %.1f km/h", other.vehicles.size(), other.mass() / 1000.0, p.x,
                            p.z, std::abs(other.speed()) * 3.6);
                for (const auto& v : other.vehicles) {
                    if (!v.def.powered()) continue;
                    ImGui::SameLine();
                    ImGui::PushID(static_cast<int>(v.id));
                    if (ImGui::SmallButton(("przejmij " + v.def.label).c_str())) {
                        m_commands.push(m_sim.currentTick() + 1, 0, TakeCabCommand{v.id});
                    }
                    ImGui::PopID();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Pneumatyka wagonow")) {
            for (std::size_t i = 0; i < train.vehicles.size(); ++i) {
                const te::dyn::AirState& a = train.vehicles[i].air;
                ImGui::Text("%2zu  PG %.2f  ZP %.2f  ZS %.2f  CH %.2f", i, a.pipe, a.aux, a.control, a.brakeCylinder());
            }
            ImGui::TreePop();
        }
    } else {
        ImGui::TextUnformatted("no train (lay some track)");
    }
    std::vector<te::rail::NodeId> switchIds;
    for (te::rail::NodeId id = 0; id < track.nodes().size(); ++id) {
        if (track.node(id).kind == te::rail::NodeKind::Switch) switchIds.push_back(id);
    }
    std::sort(switchIds.begin(), switchIds.end(), [&](te::rail::NodeId x, te::rail::NodeId y) {
        return track.node(x).number != track.node(y).number ? track.node(x).number < track.node(y).number : x < y;
    });
    char header[48];
    std::snprintf(header, sizeof(header), "Zwrotnice (%zu)###switches", switchIds.size());
    const bool openSwitches = !switchIds.empty() &&
                              ImGui::CollapsingHeader(header, switchIds.size() <= 12 ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    int shown = 0;
    for (te::rail::NodeId id : openSwitches ? switchIds : std::vector<te::rail::NodeId>{}) {
        const te::rail::TrackNode& n = track.node(id);
        ImGui::PushID(static_cast<int>(id));
        if (shown++ % 4 != 0) ImGui::SameLine();
        char label[48];
        std::snprintf(label, sizeof(label), "zwr. %u: %s", n.number != 0 ? static_cast<unsigned>(n.number) : id,
                      n.state == te::rail::SwitchState::Diverging ? "zwrotny" : "prosty");
        if (ImGui::Button(label)) {
            toggleSwitch(id);
        }
        ImGui::PopID();
    }
    if (!m_editorActive && !m_sim.lastEditError().empty()) {
        ImGui::TextColored({1, 0.4f, 0.3f, 1}, "%s", m_sim.lastEditError().c_str());
    }
    if (m_editorActive && !m_options.editorApp) {
        drawEditorPanel();
    }
    ImGui::End();
}

void App::drawEditorWindow() {
    if (!m_options.editorApp || !m_editorActive || fullScreenTool()) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({0.f, 0.f}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({kEditorWindowWidth, display.y}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.9f);
    ImGui::Begin("Editor", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_HorizontalScrollbar);
    if (m_editorEmbedded && ImGui::Button("Wróć do menu")) {
        ImGui::End();
        leaveEditorMode();
        return;
    }
    drawEditorPanel();
    ImGui::End();
}

int App::run() {
    if (!init()) {
        return 1;
    }
    if (m_options.exportVehicles) return 0;
    TE_LOG_INFO("app", "Running at {} TPS", m_clock.ticksPerSecond());

    double last = te::nowSeconds();
    while (!m_window->shouldClose()) {
        TE_PROFILE_FRAME();
        const double now = te::nowSeconds();
        const double frameSeconds = m_options.recordDir.empty() ? now - last : 1.0 / 30.0;
        last = now;

        m_window->pollEvents();
        if (m_window->input().wasPressed(Key::F11)) {
            m_window->setFullscreen(!m_window->fullscreen());
            m_settingsSaveAt = te::nowSeconds() + 1.0;
        }
        if (m_settingsSaveAt > 0.0 && te::nowSeconds() >= m_settingsSaveAt) {
            m_settingsSaveAt = 0.0;
            saveSettings();
        }
        if (m_deferredLoad) {
            auto load = std::move(m_deferredLoad);
            m_deferredLoad = nullptr;
            load();
        }
        m_ui->beginFrame();
        {
            static int switchFrame = 0;
            if (!m_options.switchStation.empty() && ++switchFrame == 40) buildStation(m_options.switchStation);
        }
        if (m_pendingScenario || m_pendingDepot || m_loadJob.valid() || m_waitChunks) {
            if (m_pendingScenario || m_pendingDepot) {
                m_loadTitle = m_pendingDepot ? std::string("Lokomotywownia")
                                             : (m_pendingScenario->world.empty() ? stationTitle(m_pendingScenario->station) : worldTitle(m_pendingScenario->world));
            }
            float progress = -1.f;
            if (m_loadJob.valid()) progress = m_loadProgress.load();
            else if (m_waitChunks) progress = 0.55f + 0.45f * m_streamer.readyFraction(m_streamFocus, 1100.0);
            MainMenu::drawLoading(m_loadTitle, progress);
            m_ui->endFrame();
            if (m_waitChunks) m_streamer.update(*m_renderer, m_streamFocus, 0.025);
            m_window->swapBuffers();
            if (++m_pendingFrames >= 2) {
                m_pendingFrames = 2;
                m_launcherActive = false;
                if (m_pendingDepot) {
                    m_pendingDepot = false;
                    m_pendingFrames = 0;
                    startDepot();
                } else if (m_pendingScenario) {
                    te::world::Scenario sc = std::move(*m_pendingScenario);
                    m_pendingScenario.reset();
                    if (m_options.editor) {
                        m_pendingFrames = 0;
                        startScenario(sc);
                        if (m_pendingCab) setCameraPreset("cab");
                        m_pendingCab = false;
                    } else {
                        m_loadScenario = sc;
                        m_loadProgress = 0.f;
                        m_loadJob = std::async(std::launch::async, [this, sc, stations = m_stationFiles, worlds = m_worldFiles] {
                            return game::loadMap(sc, stations, worlds, &m_loadProgress);
                        });
                    }
                } else if (m_loadJob.valid() && m_loadJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    const std::shared_ptr<LoadedMap> map = m_loadJob.get();
                    if (applyLoadedMap(*map)) {
                        finishScenario(*m_loadScenario);
                        m_waitChunks = true;
                        m_waitStarted = te::nowSeconds();
                    } else {
                        m_pendingFrames = 0;
                        m_launcherActive = true;
                    }
                    m_loadScenario.reset();
                } else if (m_waitChunks && (m_streamer.ready(m_streamFocus, 1100.0) || te::nowSeconds() - m_waitStarted > 30.0)) {
                    m_waitChunks = false;
                    m_pendingFrames = 0;
                    if (m_pendingCab) setCameraPreset("cab");
                    m_pendingCab = false;
                }
            }
            last = te::nowSeconds();
            continue;
        }
        if (m_launcherActive && !m_advancedLauncher && !m_options.launcher) {
            drawMenuScreen(frameSeconds);
            SettingsState settings = settingsState();
            bool changed = false;
            const MenuInfo info = menuInfo();
            MenuAction action = MenuAction::None;
            if (m_journeyOpen) {
                switch (m_journey.draw()) {
                case JourneyAction::Play:
                    m_pendingScenario = m_journey.scenario();
                    m_pendingCab = m_journey.startInCab();
                    m_journeyOpen = false;
                    break;
                case JourneyAction::Back: m_journeyOpen = false; break;
                case JourneyAction::Advanced:
                    m_journeyOpen = false;
                    m_advancedLauncher = true;
                    break;
                default: break;
                }
            } else {
                ImGui::BeginDisabled(m_import.isOpen());
                action = m_menu.drawMain(info, settings, changed);
                ImGui::EndDisabled();
                m_import.draw();
                if (m_import.takeImported()) {
                    m_modelPaths.clear();
                    m_vehicleModels.clear();
                    loadVehicles();
                }
            }
            if (changed) applySettingsState(settings);
            switch (action) {
            case MenuAction::Play:
                if (auto lastScenario = te::world::loadScenarioFile(lastScenarioPath(m_assetsDir))) m_pendingScenario = std::move(lastScenario).value();
                break;
            case MenuAction::Choose: {
                scanStations();
                scanWorlds();
                std::vector<LauncherStation> stations, worlds;
                for (const StationEntry& s : m_stations) stations.push_back({s.first, s.second, m_stationFiles[s.first]});
                for (const StationEntry& w : m_worlds) worlds.push_back({w.first, w.second, m_worldFiles[w.first]});
                m_launcher.setStations(stations);
                m_journey.refresh(std::move(stations), std::move(worlds));
                m_journeyOpen = true;
                break;
            }
            case MenuAction::LoadSave:
            case MenuAction::DeleteSave: {
                const auto saves = listSaves();
                const int pick = m_menu.pickedSave();
                if (pick >= 0 && pick < static_cast<int>(saves.size())) {
                    const auto& file = saves[static_cast<std::size_t>(pick)].first;
                    if (action == MenuAction::DeleteSave) {
                        std::error_code ec;
                        std::filesystem::remove(file, ec);
                        m_saveListAt = -1.0;
                    } else if (auto sc = te::world::loadScenarioFile(file)) {
                        m_pendingScenario = std::move(sc).value();
                    } else {
                        ui::toast(sc.error().message, true);
                    }
                }
                break;
            }
            case MenuAction::Depot: m_pendingDepot = true; break;
            case MenuAction::Editor: enterEditorMode(0); break;
            case MenuAction::Generator: enterEditorMode(1); break;
            case MenuAction::WorldCreator: enterEditorMode(2); break;
            case MenuAction::Import: m_import.open(); break;
            case MenuAction::Quit: m_window->requestClose(); break;
            default: break;
            }
            const auto fb = m_window->framebufferSize();
            if (!m_window->isMinimized()) m_renderer->render(m_camera, static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
            m_ui->endFrame();
            if (!m_options.screenshotPath.empty() && ++m_frameCounter == m_options.screenshotFrame) {
                saveScreenshot(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
                m_window->requestClose();
            }
            recordFrame(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
            m_window->swapBuffers();
            last = te::nowSeconds();
            continue;
        }
        if (m_launcherActive) {
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            bool play = false;
            {
                ui::DebugStyle debugStyle;
                play = m_launcher.draw(size.x, size.y);
                if (!m_options.launcher) {
                    ImGui::SetNextWindowPos({size.x - 16.f, 16.f}, ImGuiCond_Always, {1.f, 0.f});
                    ImGui::Begin("##back_to_menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
                    if (ImGui::Button("<- Menu główne", {180.f, 34.f})) m_advancedLauncher = false;
                    ImGui::End();
                }
            }
            if (m_launcher.takeVehiclesChanged()) {
                m_modelPaths.clear();
                m_vehicleModels.clear();
                loadVehicles();
            }
            if (play) m_pendingScenario = m_launcher.scenario();
            if (m_launcher.takeDepotRequest()) m_pendingDepot = true;
            if (const int tool = m_launcher.takeToolRequest(); tool != 0) enterEditorMode(tool == 2 ? 1 : 0);
            if (m_launcher.quitRequested()) m_window->requestClose();
            const auto fb = m_window->framebufferSize();
            if (!m_window->isMinimized()) m_renderer->render(m_camera, static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
            m_ui->endFrame();
            if (!m_options.screenshotPath.empty() && ++m_frameCounter == m_options.screenshotFrame) {
                saveScreenshot(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
                m_window->requestClose();
            }
            recordFrame(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
            m_window->swapBuffers();
            last = te::nowSeconds();
            continue;
        }
        profileMark("ImGui nowa klatka");
        handleInput();
        updateCamera(frameSeconds);
        applyCameraPath();
        m_driveTime += frameSeconds;
        while (m_driveNext < m_driveScript.size() && m_driveScript[m_driveNext].first <= m_driveTime) {
            m_commands.push(m_sim.currentTick() + 1, 0, m_driveScript[m_driveNext++].second);
        }
        profileMark("wejscie + kamera");

        // --- Simulation: fixed 60 Hz ---
        const te::u32 ticks = m_clock.advance(frameSeconds);
        const te::Stopwatch tickTimer;
        for (te::u32 i = 0; i < ticks; ++i) {
            TE_PROFILE_ZONE_N("SimTick");
            m_sim.tick(m_clock.tickSeconds(), m_commands);
        }
        updateStats(frameSeconds, tickTimer.elapsedMs(), ticks);
        profileMark("symulacja");

        // --- Render ---
        if (m_window->isMinimized()) {
            m_ui->endFrame();
            continue;
        }
        const te::Stopwatch renderTimer;
        m_renderer->pollShaderHotReload();
        submitScene(m_clock.alpha());
        profileMark("scena: kamera, inne");
        if (!m_bareMode) {
            if (m_sim.lastEditError() != m_toastEditError) {
                m_toastEditError = m_sim.lastEditError();
                ui::toast(m_toastEditError, true);
            }
            if (m_mapMessage != m_toastMapMessage) {
                m_toastMapMessage = m_mapMessage;
                if (m_editorActive) ui::toast(m_toastMapMessage);
            }
            drawWorldLabels();
            drawHud();
            drawMinimap();
            drawEditorToolbar();
            {
                ui::DebugStyle debugStyle;
                drawCabDashboard();
                drawCabPanel();
                drawDebugPanel();
                drawEditorWindow();
                drawToolPanel();
                if (m_depot) drawDepotWindow();
            }
        }
        if (!m_bareMode) {
            if (m_editorActive) ui::drawToasts(140.f, kToolPanelWidth + 24.f);
            else ui::drawToasts();
        }
        if (m_pauseMenu) {
            SettingsState settings = settingsState();
            bool changed = false;
            const MenuAction action = m_menu.drawPause(settings, changed);
            if (changed) applySettingsState(settings);
            if (action == MenuAction::Resume) setPauseMenu(false);
            if (action == MenuAction::Save) {
                saveGame();
                setPauseMenu(false);
            }
            if (action == MenuAction::BackToMenu) {
                setPauseMenu(false);
                returnToLauncher();
            }
            if (action == MenuAction::Quit) m_window->requestClose();
        }
        if (m_options.editorApp) {
            if (const auto worldStem = m_worldCreator.draw()) {
                m_toolOnly = false;
                scanWorlds();
                setEditorActive(false);
                buildWorld(*worldStem);
            }
            if (const auto stn = m_generator.draw()) {
                m_toolOnly = false;
                scanStations();
                scanWorlds();
                buildStation(stn->stem().string());
                setEditorActive(true);
            }
            if (m_toolOnly && !fullScreenTool()) leaveEditorMode();
        }
        profileMark("okna UI (budowa)");
        const auto fb = m_window->framebufferSize();
        m_renderer->render(m_camera, static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
        profileMark("renderer (komendy GPU)");
        m_ui->endFrame();
        profileMark("UI rysowanie");
        m_renderCpuMs = renderTimer.elapsedMs();
        if (!m_options.screenshotPath.empty() && ++m_frameCounter == m_options.screenshotFrame) {
            saveScreenshot(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
            logProfile();
            m_window->requestClose();
        }
        recordFrame(static_cast<te::u32>(fb.width), static_cast<te::u32>(fb.height));
        m_window->swapBuffers();
        profileMark("swap (czekanie na GPU / vsync)");
        profileFrameEnd(frameSeconds);
        if (m_fpsLimit > 0) {
            // Frame limiter (F1): sleep away the rest of the frame, the last ~1.5 ms spun for accuracy.
            const double target = 1.0 / m_fpsLimit;
            for (double left = target - (te::nowSeconds() - now); left > 0.0; left = target - (te::nowSeconds() - now)) {
                if (left > 0.0015) std::this_thread::sleep_for(std::chrono::microseconds(static_cast<long long>((left - 0.0015) * 1e6)));
                else std::this_thread::yield();
            }
        }
        // FPS in the window title: costs nothing on the GPU and does not need ImGui.
        ++m_titleFrames;
        m_titleTime += frameSeconds;
        if (m_titleTime >= 0.5) {
            const double fps = m_titleFrames / m_titleTime;
            m_window->setTitle(std::format("785 | {:.0f} FPS ({:.2f} ms){}{}", fps, 1000.0 / fps, m_window->vsync() ? "" : " | vsync off",
                                           m_bareMode ? " | bez UI (F10)" : ""));
            m_titleFrames = 0;
            m_titleTime = 0.0;
        }
    }
    logProfile();
    m_ui.reset();
    m_renderer.reset();
    m_device.reset();
    m_window.reset();
    return 0;
}

} // namespace game
