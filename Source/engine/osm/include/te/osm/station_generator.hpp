#pragma once

// Station generator (M5.6): OSM data + area polygon -> station file text (.stn, te/world/station_file.hpp).
// C++ port of tools/station_gen.py (the Python script stays the reference; tests compare both on the same data).
// Writes tracks (gauge 1435), switches, track numbers, buffer stops, connectors at every exit through the polygon,
// platforms, ground, roads, buildings (gable roofs on small houses), vegetation zones, single trees, fences, props.
// Axes: x = east, z = south, metres from the origin. Data (c) OpenStreetMap contributors, ODbL.

#include "te/osm/osm_data.hpp"
#include "te/world/terrain.hpp"

#include <string>
#include <utility>
#include <vector>

namespace te::osm {

struct GeneratorInput {
    std::vector<std::pair<double, double>> ringLonLat; // area polygon, lon lat, no closing point
    double lat0 = 0.0, lon0 = 0.0;                     // origin (see polygonOrigin)
    std::string name = "station";
    std::string startTrack = "1";
    u32 seed = 785;
    // Contents of assets/mods/buildings/classes.txt: "<class> <height m> <auto|flat> <tag>=<v1>,<v2> ..." per line, '#' comments.
    std::string buildingClasses;
    // Connector names by exit direction: "N".."NW" or "N:<line ref>" -> name (GeoJSON properties.exits).
    std::vector<std::pair<std::string, std::string>> exitNames;
    // Heights (te::osm::buildTerrain), written as hm / hr records; empty = flat ground.
    world::Terrain terrain;
};

struct GeneratorResult {
    std::string text;    // .stn contents
    std::string summary; // counts, connectors (several lines)
    std::vector<std::string> warnings;
};

// Area centroid of the polygon (as station_gen.py without --origin): lat, lon.
[[nodiscard]] std::pair<double, double> polygonOrigin(const std::vector<std::pair<double, double>>& ringLonLat);

// `data` should be merged (loadOsmFiles does it).
[[nodiscard]] GeneratorResult generateStation(const OsmData& data, const GeneratorInput& input);

// Overpass QL for the data the generator needs around the polygon (300 m margin; station names 15 km around),
// with the OpenRailwayMap tags kept (signals, level crossings, speed, electrification come with the rail ways).
// The answer goes to assets/osm/<name>.json.gz. The editor has no network access: run it on overpass-api.de.
[[nodiscard]] std::string overpassQuery(const std::vector<std::pair<double, double>>& ringLonLat);

// "Łódź Kaliska" -> "Lodz Kaliska" (Latin letters without diacritics, other non-ASCII dropped).
[[nodiscard]] std::string asciiName(std::string_view utf8);
// "Łódź Kaliska" -> "lodz_kaliska" ("station" if empty).
[[nodiscard]] std::string slugName(std::string_view utf8);

} // namespace te::osm
