#pragma once

// Terrain heights from GUGiK's digital terrain model (NMT, WCS of mapy.geoportal.gov.pl, open data): a cropped GeoTIFF of the
// station area (a few hundred kB), turned into te::world::Terrain. No tiles or regions are downloaded, only the requested box.

#include "te/core/result.hpp"
#include "te/osm/pbf.hpp"
#include "te/world/terrain.hpp"

#include <span>
#include <string>
#include <utility>

namespace te::osm {

// WGS84 lon, lat [deg] -> PL-1992 (EPSG:2180) easting, northing [m].
[[nodiscard]] std::pair<double, double> lonLatToPl1992(double lon, double lat) noexcept;

struct NmtRequest {
    std::string url;
    double e0 = 0.0, n0 = 0.0, e1 = 0.0, n1 = 0.0; // EPSG:2180 box
    int width = 0, height = 0;                      // pixels
};

// Request for the box (lat/lon, margin [m] added all around); pixels of `cell` metres, at most 1200 in either direction.
[[nodiscard]] NmtRequest nmtRequest(const GeoBox& box, double marginM = 100.0, double cell = 4.0);

struct Raster {
    double e0 = 0.0, n1 = 0.0; // west and north edge
    double cell = 1.0;
    int w = 0, h = 0;
    std::vector<float> v; // row 0 = north
    // Bilinear height at (e, n); NaN outside or on no data.
    [[nodiscard]] double at(double e, double n) const noexcept;
};

// Uncompressed little-endian float32 GeoTIFF (what the service returns) for the request `req`.
[[nodiscard]] Result<Raster> parseNmtTiff(std::span<const u8> bytes, const NmtRequest& req);

// Grid over the local box [x0, x1] x [z0, z1] (metres from lat0/lon0, x east, z south), heights above the origin point.
// Gaps are filled from neighbours. Error when the raster has no data around the origin.
[[nodiscard]] Result<world::Terrain> buildTerrain(const Raster& raster, double lat0, double lon0, double x0, double z0, double x1, double z1,
                                                  double cell = 6.0);

} // namespace te::osm
