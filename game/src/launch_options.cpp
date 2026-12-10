#include "app.hpp"

#include <cstdlib>
#include <string_view>

// Options:
//   --screenshot <file.png>  save a PNG after --frames N frames (default 60), then exit
//   --launcher               open the old launcher (debug)
//   --menu                   open the main menu (default without --station/--map/--editor/--screenshot)
//   --camera origin|train|cab|station|ladder|plan  starting camera preset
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
        } else if (arg == "--loco" && hasValue) {
            options.loco = argv[++i];
        } else if (arg == "--export-vehicles") {
            options.exportVehicles = true;
        } else if (arg == "--launcher") {
            options.launcher = true;
        } else if (arg == "--menu") {
            options.menu = true;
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
        } else if (arg == "--generator") {
            options.openGenerator = true;
        } else if (arg == "--no-vsync") {
            options.vsync = false;
        } else if (arg == "--camera" && hasValue) {
            options.cameraPreset = argv[++i];
        }
    }
    return options;
}
