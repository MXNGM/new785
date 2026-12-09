#pragma once

// Station files (.stn): text, one record per line, '#' = comment. Written by tools/osm_station.py
// (from OpenStreetMap) and by saveStationFile. Stations are data: the game lists assets/stations/*.stn.
//   station <Name_with_underscores>     display name
//   gauge <m>                           gauge of the following segments (default 1.435)
//   s x0 z0 x1 z1 x2 z2 x3 z3           cubic segment on y = 0, numbered in order
//   s x0 y0 z0 ... x3 y3 z3             the same with heights (12 numbers)
//   j seg end seg end                   joint (end 0 = start, 1 = end)
//   w number seg end seg end seg end    switch: common, straight, diverging
//   t seg track                         track number (kept for later: names, SRK)
//   start seg s dir                     start position of the player's train
//   p x0 z0 x1 z1 width                 platform piece (centre line, width)
//   origin lat lon                      informational

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace te::world {

// Platform piece: centre line from (x0, z0) to (x1, z1) on the ground plane, width [m].
struct PlatformPiece {
    double x0 = 0, z0 = 0, x1 = 0, z1 = 0, width = 0;
};

struct StationFile {
    std::string name; // display name ("Czestochowa Osobowa"); empty = file stem
    rail::TrackNetwork net;
    rail::TrackPosition start{};
    std::vector<PlatformPiece> platforms;
};

[[nodiscard]] Result<StationFile> parseStationFile(std::string_view text);
[[nodiscard]] Result<StationFile> loadStationFile(const std::filesystem::path& path);
[[nodiscard]] std::string formatStationFile(const StationFile& station);
[[nodiscard]] Result<bool> saveStationFile(const std::filesystem::path& path, const StationFile& station);

} // namespace te::world
