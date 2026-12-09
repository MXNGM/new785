#pragma once

// Mods: the game content lives in assets/mods/ and is found by scanning each folder and its
// subfolders up to 5 levels deep (mods/vehicles/sm42/sm42.veh works too):
//   mods/vehicles/**.veh     locos and wagons (id = file stem), format: te/dyn/vehicle_io.hpp
//   mods/stations/**.stn     stations, format: te/world/station_file.hpp
//   mods/tracks/**.txt       turnout prefabs (format below); mods/tracks/user.txt = the player's own
//   mods/consists/default.txt  player train before the launcher (M4.5), format below
// Nothing in the code knows a vehicle, station or turnout by name.
// Turnout files (one record per line, '#' = comment):
//   turnout <gauge_mm> <radius_m> <n> <Name_with_underscores>   diverging arc R, crossing angle 1:n
// Consist files:
//   train <id> <id> ...      player train (loco first)
//   cut <id> <id> ...        parked cut of wagons

#include "te/core/result.hpp"
#include "te/rail/curve_builders.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace te::world {

struct TurnoutPrefab {
    std::string name;
    double gauge = 1.435; // [m]
    double radius = 190.0;
    double ratio = 9.0; // 1:n
    [[nodiscard]] rail::TurnoutType type() const noexcept;
};

struct ConsistFile {
    std::vector<std::string> train;
    std::vector<std::string> cut;
};

[[nodiscard]] Result<std::vector<TurnoutPrefab>> parseTurnoutFile(std::string_view text);
[[nodiscard]] std::string formatTurnout(const TurnoutPrefab& t);
// Limits for prefabs and typed-in turnouts: radius 60..3000 m, 1:4.5..1:30.
[[nodiscard]] bool validTurnout(const TurnoutPrefab& t) noexcept;
[[nodiscard]] Result<ConsistFile> parseConsistFile(std::string_view text);
// Files with `ext` in dir and its subfolders, at most 5 levels deep, sorted.
[[nodiscard]] std::vector<std::filesystem::path> scanModFiles(const std::filesystem::path& dir, const std::string& ext);

} // namespace te::world
