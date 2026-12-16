#pragma once

// Scenario (M4.5 launcher): a station plus consists standing on its tracks. Text, one record per
// line, '#' = comment, unknown record = error:
//   scenario 1                         format version (first record)
//   station <stem>                     station file stem (mods/stations/**/<stem>.stn)
//   world <stem>                       or a world of station tiles (mods/worlds/<stem>.wld), segment ids of the world
//   switch <node> <0|1>                switch set straight / diverging (saved games)
//   consist <segment> <s> <dir> [player] [handbrake]   front vehicle centre on a segment, dir 1|-1
//   v <id>[@skin] <id> ...             vehicles of the last consist, front first (ids = .veh stems,
//                                      skin = painting stem from model/skins.txt, default = first)
// Segment ids are those of the station as built by the game (stable for an unchanged .stn).

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace te::world {

struct ScenarioConsist {
    rail::TrackPosition front;
    std::vector<std::string> vehicles;
    std::vector<std::string> skins; // per vehicle, "" = default; may be shorter than vehicles
    bool player = false;
    bool handbrake = false;
    std::vector<std::string> engines; // per vehicle, "" = the original engine; may be shorter than vehicles
    std::vector<std::string> generators; // per vehicle, "" = the original generator (.785.gen)
    std::vector<std::string> gearboxes;  // per vehicle, "" = the original gearbox (.785.gbx)
    std::vector<std::string> air;     // per vehicle, "" = as in the .veh; "air.key=value,..." (wear, leaks, volumes)
    std::vector<std::string> tractionMotors; // per vehicle, "" = the original traction motors (.785.tm)
};

struct ScenarioSwitch {
    rail::NodeId node = rail::kInvalidId;
    bool diverging = false;
};

struct Scenario {
    std::string station;
    std::string world; // set instead of station for a world
    std::vector<ScenarioConsist> consists;
    std::vector<ScenarioSwitch> switches;
    bool noPlayer = false; // consists only stand on the tracks, free camera
};

[[nodiscard]] Result<Scenario> parseScenario(std::string_view text);
[[nodiscard]] std::string formatScenario(const Scenario& scenario);
[[nodiscard]] Result<Scenario> loadScenarioFile(const std::filesystem::path& path);
[[nodiscard]] Result<bool> saveScenarioFile(const std::filesystem::path& path, const Scenario& scenario);

} // namespace te::world
