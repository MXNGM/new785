#pragma once

// Station files (.stn): text, one record per line, '#' = comment. Written by tools/osm_station.py
// (from OpenStreetMap) and by saveStationFile. Stations are data: the game lists assets/mods/stations/ (subfolders too).
//   station <Name_with_underscores>     display name
//   gauge <m>                           gauge of the following segments (default 1.435)
//   s x0 z0 x1 z1 x2 z2 x3 z3           cubic segment, rail head at y = kRailHeadHeight, numbered in order
//   s x0 y0 z0 ... x3 y3 z3             the same with heights (12 numbers)
//   j seg end seg end                   joint (end 0 = start, 1 = end)
//   w number seg end seg end seg end    switch: common, straight, diverging
//   t seg track                         track number (leading digits: "12a" -> 12)
//   b seg end                           buffer stop at a free end
//   start seg s dir                     start position of the player's train
//   p x0 z0 x1 z1 width [height]        platform piece (centre line, width, top above rail head, default 0.76)
//   origin lat lon                      informational
// Scenery (M5, written by tools/station_gen.py; te/world/scenery.hpp). Points are x z pairs, metres, y = 0
// (ground level; rail head is 0.45 above it). A closing point equal to the first one is dropped:
//   ground x z x z ...                  grass polygon (>= 3 points, simple, either winding); several allowed
//   road width x z x z ...              road centre polyline (>= 2 points), flat asphalt `width` wide
//   bld height x z x z ...              building footprint (>= 3 points), box with a flat roof `height` high
//   house height roof x z x z ...       the same with a gable roof: ridge `roof` above the walls, along the longer side
//   fence kind x z x z ...              fence polyline (>= 2 points): 0 metal mesh, 1 concrete, 2 brick, 3 wood
//   veg density x z x z ...             vegetation zone (>= 3 points): trees per hectare from a hash, 0 = clearing
//   prop model x z yaw                  object pack/<pack>/prop/<model>/<model>.glb, yaw in degrees
//   tree variant x z [x z ...]          trees of one variant (0..kTreeVariants-1) at the given points
//   gp material z x count               ground paint: `count` 1 m cells from (x, z) eastwards; 1 sand, 2 grass, 3 stone, 4 asphalt
//   c tracks Name seg end [seg end]     connector (after its segments): 1 or 2 tracks, `seg end` = outer free end of each
//                                       connector track, left to right looking outwards (te/world/connector.hpp)

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/connector.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace te::world {

inline constexpr double kRailHeadHeight = 0.45; // rail head above the ground (y = 0) [m]

struct StationFile {
    std::string name; // display name ("Czestochowa Osobowa"); empty = file stem
    rail::TrackNetwork net;
    rail::TrackPosition start{};
    std::vector<PlatformPiece> platforms;
    Scenery scenery;
    std::vector<Connector> connectors;
};

[[nodiscard]] Result<StationFile> parseStationFile(std::string_view text);
[[nodiscard]] Result<StationFile> loadStationFile(const std::filesystem::path& path);
[[nodiscard]] std::string formatStationFile(const StationFile& station);
[[nodiscard]] Result<bool> saveStationFile(const std::filesystem::path& path, const StationFile& station);

} // namespace te::world
