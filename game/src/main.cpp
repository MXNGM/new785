#include "app.hpp"

#include "te/assets/e3d_import.hpp"

#include <cstdio>
#include <cstring>
#include <sstream>

// 785.exe: the game. Options: game/src/launch_options.cpp. The station editor is 785editor.exe (editor/main.cpp).
// Headless import: 785.exe --import-e3d <file.e3d> <vehicles dir>/<name> [skin=number,skin=number,...]
int main(int argc, char** argv) {
    if (argc >= 4 && std::strcmp(argv[1], "--import-e3d") == 0) {
        te::assets::E3dImportOptions o;
        o.e3dFile = argv[2];
        o.outDir = std::filesystem::path(argv[3]) / "model";
        if (argc >= 5) {
            std::stringstream ss(argv[4]);
            std::string item;
            while (std::getline(ss, item, ',')) {
                const auto eq = item.find('=');
                o.skins.push_back({item.substr(0, eq), eq == std::string::npos ? std::string{} : item.substr(eq + 1)});
            }
        }
        auto r = te::assets::importE3d(o);
        std::printf("%s\n", r ? r.value().c_str() : r.error().message.c_str());
        return r ? 0 : 1;
    }
    game::App app(game::parseLaunchOptions(argc, argv));
    return app.run();
}
