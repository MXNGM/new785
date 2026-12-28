// stationgen: OSM area -> 785 station file (.stn), the C++ generator of 785editor from the command line.
// Same arguments as tools/station_gen.py (offline: --json is required):
//   stationgen --polygon assets/osm/bedzin.geojson --json assets/osm/bedzin.json.gz assets/osm/bedzin_barriers.json.gz
//              --out assets/mods/stations/bedzin.stn [--name N] [--origin lat lon] [--start-track 1] [--seed 785]
//              [--exit-name N=Name ...]
//   stationgen --polygon x.geojson --query     print the Overpass query for the area (with OpenRailwayMap tags)
//   stationgen --polygon x.geojson --nmt-url   print the GUGiK NMT request (GeoTIFF of the area); pass the file with --nmt f.tif

#include "te/osm/nmt.hpp"
#include "te/osm/osm_data.hpp"
#include "te/osm/station_generator.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string_view>
#include <tuple>

int main(int argc, char** argv) {
    std::filesystem::path polygonPath, outPath;
    std::vector<std::filesystem::path> json;
    te::osm::GeneratorInput in;
    std::string name;
    bool haveOrigin = false;
    bool query = false, nmtUrl = false;
    std::filesystem::path nmtPath;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        auto more = [&] { return i + 1 < argc && argv[i + 1][0] != '-'; };
        if (a == "--polygon" && more()) polygonPath = argv[++i];
        else if (a == "--out" && more()) outPath = argv[++i];
        else if (a == "--query") query = true;
        else if (a == "--nmt-url") nmtUrl = true;
        else if (a == "--nmt" && more()) nmtPath = argv[++i];
        else if (a == "--name" && i + 1 < argc) name = argv[++i];
        else if (a == "--start-track" && i + 1 < argc) in.startTrack = argv[++i];
        else if (a == "--classes" && i + 1 < argc) {
            std::ifstream cf(argv[++i], std::ios::binary);
            in.buildingClasses.assign(std::istreambuf_iterator<char>(cf), std::istreambuf_iterator<char>());
        }
        else if (a == "--seed" && i + 1 < argc) in.seed = static_cast<te::u32>(std::strtoul(argv[++i], nullptr, 10));
        else if (a == "--origin" && i + 2 < argc) {
            in.lat0 = std::atof(argv[++i]);
            in.lon0 = std::atof(argv[++i]);
            haveOrigin = true;
        } else if (a == "--json") {
            while (more()) json.emplace_back(argv[++i]);
        } else if (a == "--exit-name" && i + 1 < argc) {
            const std::string_view kv = argv[++i];
            const auto eq = kv.find('=');
            if (eq != std::string_view::npos) {
                std::string k(kv.substr(0, eq));
                for (char& c : k) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                in.exitNames.emplace_back(k, std::string(kv.substr(eq + 1)));
            }
        } else {
            std::fprintf(stderr, "unknown or incomplete argument: %s\n", argv[i]);
            return 2;
        }
    }
    if (query && !polygonPath.empty()) {
        auto p = te::osm::loadPolygonGeoJson(polygonPath);
        if (!p) {
            std::fprintf(stderr, "%s\n", p.error().message.c_str());
            return 1;
        }
        std::printf("%s\n", te::osm::overpassQuery(p.value().lonLat).c_str());
        return 0;
    }
    if (nmtUrl && !polygonPath.empty()) {
        auto p = te::osm::loadPolygonGeoJson(polygonPath);
        if (!p) {
            std::fprintf(stderr, "%s\n", p.error().message.c_str());
            return 1;
        }
        te::osm::GeoBox box{1e9, 1e9, -1e9, -1e9};
        for (const auto& [lon, lat] : p.value().lonLat) {
            box.south = std::min(box.south, lat);
            box.north = std::max(box.north, lat);
            box.west = std::min(box.west, lon);
            box.east = std::max(box.east, lon);
        }
        std::printf("%s\n", te::osm::nmtRequest(box).url.c_str());
        return 0;
    }
    if (polygonPath.empty() || outPath.empty() || json.empty()) {
        std::fprintf(stderr, "usage: stationgen --polygon x.geojson --json a.json.gz [b.json.gz] --out x.stn\n");
        return 2;
    }
    auto poly = te::osm::loadPolygonGeoJson(polygonPath);
    if (!poly) {
        std::fprintf(stderr, "%s\n", poly.error().message.c_str());
        return 1;
    }
    in.ringLonLat = poly.value().lonLat;
    in.name = !name.empty() ? name : !poly.value().name.empty() ? poly.value().name : polygonPath.stem().string();
    for (auto& e : poly.value().exits) {
        bool given = false;
        for (const auto& g : in.exitNames) given = given || g.first == e.first;
        if (!given) in.exitNames.push_back(e);
    }
    if (!haveOrigin) std::tie(in.lat0, in.lon0) = te::osm::polygonOrigin(in.ringLonLat);
    if (!nmtPath.empty()) {
        te::osm::GeoBox box{1e9, 1e9, -1e9, -1e9};
        for (const auto& [lon, lat] : in.ringLonLat) {
            box.south = std::min(box.south, lat);
            box.north = std::max(box.north, lat);
            box.west = std::min(box.west, lon);
            box.east = std::max(box.east, lon);
        }
        const te::osm::NmtRequest req = te::osm::nmtRequest(box);
        std::ifstream tf(nmtPath, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(tf)), std::istreambuf_iterator<char>());
        auto raster = te::osm::parseNmtTiff({reinterpret_cast<const te::u8*>(bytes.data()), bytes.size()}, req);
        if (!raster) {
            std::fprintf(stderr, "nmt: %s\n", raster.error().message.c_str());
            return 1;
        }
        double x0 = 1e18, z0 = 1e18, x1 = -1e18, z1 = -1e18;
        const double kx = 111320.0 * std::cos(in.lat0 * 3.14159265358979323846 / 180.0);
        for (const auto& [lon, lat] : in.ringLonLat) {
            x0 = std::min(x0, (lon - in.lon0) * kx);
            x1 = std::max(x1, (lon - in.lon0) * kx);
            z0 = std::min(z0, -(lat - in.lat0) * 110540.0);
            z1 = std::max(z1, -(lat - in.lat0) * 110540.0);
        }
        auto t = te::osm::buildTerrain(raster.value(), in.lat0, in.lon0, x0 - 150.0, z0 - 150.0, x1 + 150.0, z1 + 150.0);
        if (!t) {
            std::fprintf(stderr, "nmt: %s\n", t.error().message.c_str());
            return 1;
        }
        in.terrain = std::move(t.value());
    }
    auto data = te::osm::loadOsmFiles(json);
    if (!data) {
        std::fprintf(stderr, "%s\n", data.error().message.c_str());
        return 1;
    }
    const auto r = te::osm::generateStation(data.value(), in);
    for (const auto& w : r.warnings) std::fprintf(stderr, "warning: %s\n", w.c_str());
    if (r.text.empty()) return 1;
    if (outPath.has_parent_path()) std::filesystem::create_directories(outPath.parent_path());
    std::ofstream out(outPath, std::ios::binary);
    out << r.text;
    if (!out) {
        std::fprintf(stderr, "cannot write %s\n", outPath.string().c_str());
        return 1;
    }
    std::printf("%s\nwritten: %s\n", r.summary.c_str(), outPath.string().c_str());
    return 0;
}
