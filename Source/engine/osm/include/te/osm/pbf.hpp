#pragma once

// Reader of OpenStreetMap .osm.pbf extracts (Geofabrik): blob header + zlib blob + protobuf PrimitiveBlock.
// Returns the same OsmData as the Overpass answer of overpassQuery() for the same area.

#include "te/osm/osm_data.hpp"

#include <filesystem>
#include <functional>
#include <utility>
#include <vector>

namespace te::osm {

struct GeoBox {
    double south = 0.0, west = 0.0, north = 0.0, east = 0.0;
    [[nodiscard]] bool contains(double lat, double lon) const noexcept {
        return lat >= south && lat <= north && lon >= west && lon <= east;
    }
};

struct OsmBoxes {
    GeoBox area;
    GeoBox stations;
};

[[nodiscard]] OsmBoxes osmBoxes(const std::vector<std::pair<double, double>>& ringLonLat);

// progress: 0..1 over all passes.
[[nodiscard]] Result<OsmData> readPbf(const std::filesystem::path& path, const OsmBoxes& boxes,
                                      const std::function<void(float)>& progress = {});

// Overpass-style JSON (as stored in assets/osm/<name>.json).
[[nodiscard]] std::string formatOverpassJson(const OsmData& data);

[[nodiscard]] Result<std::string> inflateZlib(std::string_view bytes, usize rawSize);

} // namespace te::osm
