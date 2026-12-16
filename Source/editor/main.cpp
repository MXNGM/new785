#include "app.hpp"

// 785editor: station editor (M5.6). Same engine and tools as the in-game editor (game/src), plus the
// "New station from OSM" window (game/src/generator_panel.hpp). Same options as 785, e.g. --station bedzin.
int main(int argc, char** argv) {
    game::LaunchOptions options = game::parseLaunchOptions(argc, argv);
    options.editorApp = true;
    options.editor = true;
    if (options.cameraPreset == "origin") options.cameraPreset = "plan";
    game::App app(options);
    return app.run();
}
