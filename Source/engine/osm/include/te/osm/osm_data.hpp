#pragma once

// OpenStreetMap data from Overpass JSON answers (`[out:json]`), plain or gzip (.json.gz), as stored in
// assets/osm/. Elements of several files are merged: one element per (type, id), tags of duplicates joined.

#include "te/core/result.hpp"
#include "te/core/types.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace te::osm {

enum class ElementType : u8 { Node, Way, Relation };

struct Member {
    ElementType type = ElementType::Way;
    i64 ref = 0;
    std::string role = "outer"; // absent role = outer
};

struct Element {
    ElementType type = ElementType::Node;
    i64 id = 0;
    bool hasPos = false;
    double lat = 0.0, lon = 0.0;
    std::vector<std::pair<std::string, std::string>> tags;
    std::vector<i64> nodes;
    std::vector<Member> members;
    bool hasMembers = false;

    [[nodiscard]] std::string_view tag(std::string_view key) const noexcept {
        for (const auto& [k, v] : tags) {
            if (k == key) return v;
        }
        return {};
    }
    [[nodiscard]] bool hasTag(std::string_view key) const noexcept {
        for (const auto& kv : tags) {
            if (kv.first == key) return true;
        }
        return false;
    }
};

struct OsmData {
    std::vector<Element> elements;
};

// Raw bytes of a file; gzip files (magic 1f 8b) are inflated.
[[nodiscard]] Result<std::string> readMaybeGzip(const std::filesystem::path& path);
[[nodiscard]] Result<std::string> gunzip(std::string_view bytes);

// Appends the elements of one Overpass answer.
[[nodiscard]] Result<bool> parseOverpassJson(std::string_view text, OsmData& out);
[[nodiscard]] Result<OsmData> loadOsmFiles(std::span<const std::filesystem::path> paths);

// One element per (type, id) in first-seen order; tags of later duplicates are added (earlier values win),
// missing position, nodes or members are taken from the duplicate.
void mergeElements(OsmData& data);

// Station polygon from GeoJSON (FeatureCollection / Feature / Polygon / MultiPolygon: first ring),
// lon lat pairs without the closing point. Properties: name and exits {"N": "Name", "SW:137": "Name"}.
struct PolygonFile {
    std::vector<std::pair<double, double>> lonLat;
    std::string name;
    std::vector<std::pair<std::string, std::string>> exits;
};
[[nodiscard]] Result<PolygonFile> parsePolygonGeoJson(std::string_view text);
[[nodiscard]] Result<PolygonFile> loadPolygonGeoJson(const std::filesystem::path& path);
[[nodiscard]] std::string formatPolygonGeoJson(const PolygonFile& polygon);

} // namespace te::osm
