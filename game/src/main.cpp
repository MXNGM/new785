#include "app.hpp"

// 785.exe: the game. Options: game/src/launch_options.cpp. The station editor is 785editor.exe (editor/main.cpp).
int main(int argc, char** argv) {
    game::App app(game::parseLaunchOptions(argc, argv));
    return app.run();
}
