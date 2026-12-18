#include "app.hpp"
#include "import_panel.hpp"

#include "te/assets/e3d_import.hpp"
#include "te/dyn/fiz_import.hpp"
#include "te/dyn/vehicle_io.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

// 785.exe: the game. Options: game/src/launch_options.cpp. The station editor is 785editor.exe (editor/main.cpp).
// Headless import: 785.exe --import-e3d <file.e3d|.mmd|.fiz> <vehicles dir>/<name> [all|skin=number,skin=number,...]
// or 785.exe --import-e3d <MaSzyna vehicle folder> <vehicles dir>/<name> (all .mmd variants and paintings).
// Sounds only: 785.exe --import-sounds <file.mmd> <vehicles dir>/<name>/model
// Brake fields of a .veh again from its .fiz: 785.exe --fix-brakes <file.fiz> <file.veh>
int main(int argc, char** argv) {
    if (argc >= 4 && std::strcmp(argv[1], "--fix-brakes") == 0) {
        auto veh = te::dyn::loadVehicleDef(argv[3]);
        auto fiz = te::dyn::vehicleDefFromFiz(argv[2]);
        if (!veh || !fiz) {
            std::printf("blad: %s\n", !veh ? veh.error().message.c_str() : fiz.error().message.c_str());
            return 1;
        }
        te::dyn::VehicleDef d = veh.value();
        d.maxBrakeForce = fiz.value().maxBrakeForce;
        d.handBrakeForce = d.handBrakeForce > 0.0 ? fiz.value().handBrakeForce : 0.0;
        d.air.maxCylinder = fiz.value().air.maxCylinder;
        d.air.distributor = fiz.value().air.distributor;
        if (auto r = te::dyn::saveVehicleDef(argv[3], d); !r) return 1;
        std::printf("%s: %.1f kN, %.2f bar\n", argv[3], d.maxBrakeForce / 1000.0, d.air.maxCylinder);
        return 0;
    }
    if (argc >= 4 && std::strcmp(argv[1], "--import-sounds") == 0) {
        const int n = te::assets::importE3dSounds(argv[2], argv[3]);
        std::printf("sounds.txt: %d\n", n);
        return n > 0 ? 0 : 1;
    }
    if (argc >= 4 && std::strcmp(argv[1], "--import-e3d") == 0 && std::filesystem::is_directory(argv[2])) {
        const std::filesystem::path target = argv[3];
        const std::string r = game::importFolder(te::assets::scanVehicleFolder(argv[2]), target.parent_path(), target.filename().string(), true,
                                                game::ps1Options(std::getenv("TE_PS1") != nullptr, std::getenv("TE_PS1") ? std::atoi(std::getenv("TE_PS1")) : 1, 1, 1));
        std::printf("%s\n", r.c_str());
        return r.starts_with("Gotowe") ? 0 : 1;
    }
    if (argc >= 4 && std::strcmp(argv[1], "--import-e3d") == 0) {
        const std::filesystem::path e3d = game::vehicleE3d(argv[2]);
        te::assets::E3dImportOptions o = game::autoImportOptions(e3d.empty() ? std::filesystem::path(argv[2]) : e3d, argv[3]);
        if (argc >= 5 && std::strcmp(argv[4], "all") != 0) {
            o.skins.clear();
            o.normals.clear();
            std::stringstream ss(argv[4]);
            std::string item;
            while (std::getline(ss, item, ',')) {
                const auto eq = item.find('=');
                o.skins.push_back({item.substr(0, eq), eq == std::string::npos ? std::string{} : item.substr(eq + 1)});
            }
        }
        auto r = te::assets::importE3d(o);
        std::printf("%s\n", r ? r.value().c_str() : r.error().message.c_str());
        if (r) std::printf("%s\n", game::writeVehicleFromFiz(o.e3dFile, argv[3]).c_str());
        return r ? 0 : 1;
    }
    game::App app(game::parseLaunchOptions(argc, argv));
    return app.run();
}
