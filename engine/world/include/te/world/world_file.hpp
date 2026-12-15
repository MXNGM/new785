#pragma once

// World (T5): station tiles placed freely and joined at their connectors (like TD2 blocks). Text, one record
// per line, '#' = comment:
//   world 1                                   format version (first record)
//   name <text...>                            display name
//   tile <station stem> <x> <z> <yaw deg>     tile i (in order): station file placed at (x, z), turned by yaw
//   tile <station stem> auto                  placed by its first link to an already placed tile (snapPlacement);
//                                             the first tile, if auto, stays at the origin
//   link <tile a> <connector a> <tile b> <connector b>   indices; joins the two connectors
// Placement turns the station about its local origin by yaw (rotation about +Y, as rail::transformedCurve), then
// moves it by (x, z). Connectors with the same track count meet end to end (joined directly when they touch, else
// by a smooth connection); a double and a single connector are joined through a turnout in the gap.

#include "te/core/result.hpp"
#include "te/rail/track_network.hpp"
#include "te/world/connector.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"
#include "te/world/station_file.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace te::world {

inline constexpr double kTransitionGap = 120.0; // gap between a double and a single connector [m]

struct Placement {
    double x = 0.0, z = 0.0;
    double yawDeg = 0.0;
};

struct WorldTile {
    std::string station;
    Placement place;
    bool autoPlace = false;
};

struct WorldLink {
    usize tileA = 0, connectorA = 0;
    usize tileB = 0, connectorB = 0;
};

struct World {
    std::string name;
    std::vector<WorldTile> tiles;
    std::vector<WorldLink> links;
};

[[nodiscard]] Result<World> parseWorld(std::string_view text);
[[nodiscard]] std::string formatWorld(const World& world);
[[nodiscard]] Result<World> loadWorldFile(const std::filesystem::path& path);
[[nodiscard]] Result<bool> saveWorldFile(const std::filesystem::path& path, const World& world);

// Local point of a tile -> world.
[[nodiscard]] glm::dvec3 placePoint(const Placement& place, const glm::dvec3& local) noexcept;
// Turns and moves everything in the station (track, platforms, scenery, start); connectors keep their ends.
void placeStation(StationFile& station, const Placement& place);

// Placement of tile B (station `b`, in its own local frame) so that its connector `cb` meets connector `ca` of the
// already placed station `a`: facing it, end to end (same track count) or kTransitionGap away with the single track
// in line with the right track of the double connector (looking outwards from the double one).
[[nodiscard]] Result<Placement> snapPlacement(const StationFile& a, usize ca, const StationFile& b, usize cb);

struct WorldTileData {
    std::string station;
    std::string name;
    Scenery scenery; // world coordinates
    std::vector<PlatformPiece> platforms;
    glm::dvec2 lo{0.0}, hi{0.0}; // bounds of track and scenery
    usize firstSegment = 0, segmentCount = 0;
};

struct AssembledWorld {
    rail::TrackNetwork net;
    rail::TrackPosition start{};
    std::vector<PlatformPiece> platforms;
    std::vector<Connector> openConnectors; // connectors not used by links (world segment ids)
    std::vector<WorldTileData> tiles;
    std::vector<Placement> places; // resolved placement of every tile (auto ones included)
};

// Joins the stations (one per world tile, in tile order, as loaded from their files) into one network.
[[nodiscard]] Result<AssembledWorld> assembleWorld(const World& world, std::vector<StationFile> stations);

} // namespace te::world
