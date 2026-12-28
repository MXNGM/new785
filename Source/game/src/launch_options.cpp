#include "app.hpp"

#include <cstdlib>
#include <string>
#include <string_view>

// Options:
//   --screenshot <file.png>  save a PNG after --frames N frames (default 60), then exit
//   --launcher               open the old launcher (debug)
//   --menu                   open the main menu (default without --station/--map/--editor/--screenshot)
//   --new-journey            open the main menu on the "Nowa jazda" screen
//   --camera origin|train|cab|station|ladder|plan|at:x,y,z,yaw,pitch  starting camera preset
//   --record <dir> <seconds>  trailer capture: fixed 1/30 s steps, every frame saved as PNG, then exit
//   --window WxH              window size (e.g. 540x960 for a vertical video)
//   --drive <file>            timed controls: "t notch N", "t brake POS SERVICE%", "t horn TONES", "t independent PCT"
//   --camera-path <file>      camera keys "t x y z yaw pitch" (seconds of the recording, metres, radians)
game::LaunchOptions game::parseLaunchOptions(int argc, char** argv) {
    game::LaunchOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--screenshot" && hasValue) {
            options.screenshotPath = argv[++i];
        } else if (arg == "--frames" && hasValue) {
            options.screenshotFrame = std::atoi(argv[++i]);
        } else if (arg == "--throttle" && hasValue) {
            options.throttle = std::atoi(argv[++i]);
        } else if (arg == "--mute") {
            options.mute = true;
        } else if (arg == "--no-debug") {
            options.noDebug = true;
        } else if (arg == "--dashboard") {
            options.dashboard = true;
        } else if (arg == "--cab-panel") {
            options.cabPanel = true;
        } else if (arg == "--lights" && hasValue) {
            options.lights = std::atoi(argv[++i]);
        } else if (arg == "--map" && hasValue) {
            options.mapPath = argv[++i];
        } else if (arg == "--station" && hasValue) {
            options.station = argv[++i];
        } else if (arg == "--switch-station" && hasValue) {
            options.switchStation = argv[++i];
        } else if (arg == "--world" && hasValue) {
            options.world = argv[++i];
        } else if (arg == "--loco" && hasValue) {
            options.loco = argv[++i];
        } else if (arg == "--export-vehicles") {
            options.exportVehicles = true;
        } else if (arg == "--launcher") {
            options.launcher = true;
        } else if (arg == "--menu") {
            options.menu = true;
        } else if (arg == "--journey-step" && hasValue) {
            options.journeyStep = std::atoi(argv[++i]);
            options.newJourney = true;
        } else if (arg == "--journey-world" && hasValue) {
            options.journeyWorld = argv[++i];
        } else if (arg == "--new-journey") {
            options.menu = true;
            options.newJourney = true;
        } else if (arg == "--autostart") {
            options.autostart = true;
        } else if (arg == "--sky" && i + 1 < argc) {
            options.sky = argv[++i];
        } else if (arg == "--sky-turn" && hasValue) {
            options.skyTurn = static_cast<float>(std::atof(argv[++i]));
        } else if (arg == "--ps1") {
            options.ps1 = true;
        } else if (arg == "--hide-ui") {
            options.hideUi = true;
        } else if (arg == "--editor") {
            options.editor = true;
        } else if (arg == "--scenario" && i + 1 < argc) {
            options.scenarioPath = argv[++i];
        } else if (arg == "--depot") {
            options.depot = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') options.depotVehicle = argv[++i];
        } else if (arg == "--world-creator") {
            options.openWorldCreator = true;
        } else if (arg == "--generator") {
            options.openGenerator = true;
        } else if (arg == "--no-vsync") {
            options.vsync = false;
        } else if (arg == "--camera" && hasValue) {
            options.cameraPreset = argv[++i];
        } else if (arg == "--record" && i + 2 < argc) {
            options.recordDir = argv[++i];
            options.recordSeconds = std::atof(argv[++i]);
        } else if (arg == "--window" && hasValue) {
            const std::string_view v = argv[++i];
            const auto x = v.find('x');
            if (x != std::string_view::npos) {
                options.windowWidth = std::atoi(std::string(v.substr(0, x)).c_str());
                options.windowHeight = std::atoi(std::string(v.substr(x + 1)).c_str());
            }
        } else if (arg == "--record-delay" && hasValue) {
            options.recordDelay = std::atof(argv[++i]);
        } else if (arg == "--drive" && hasValue) {
            options.driveScript = argv[++i];
        } else if (arg == "--camera-path" && hasValue) {
            options.cameraPath = argv[++i];
        }
    }
    return options;
}
