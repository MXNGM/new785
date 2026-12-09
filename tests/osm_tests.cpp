#include "te/osm/osm_data.hpp"
#include "te/osm/station_generator.hpp"
#include "te/osm/station_merge.hpp"
#include "te/world/station_file.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>

using namespace te;

namespace {
const std::filesystem::path kOsm = std::filesystem::path(TE_SOURCE_DIR) / "assets" / "osm";

std::string withoutLine(std::string text, std::string_view prefix) {
    const auto at = text.find("\n" + std::string(prefix));
    if (at == std::string::npos) return text;
    const auto end = text.find('\n', at + 1);
    text.erase(at, end - at);
    return text;
}
} // namespace

TEST_CASE("overpass JSON: elements, tags, escapes, merge of duplicates") {
    osm::OsmData d;
    const auto r = osm::parseOverpassJson(R"({"version":0.6,"elements":[
        {"type":"node","id":1,"lat":50.5,"lon":19.25,"tags":{"railway":"switch","ref":"12","name":"Łazienki \"A\""}},
        {"type":"way","id":7,"nodes":[1,2,3],"tags":{"railway":"rail","gauge":"1435"}},
        {"type":"relation","id":9,"members":[{"type":"way","ref":7,"role":"outer"}],"tags":{"type":"multipolygon"}},
        {"type":"node","id":1,"lat":50.5,"lon":19.25}]})",
                                          d);
    REQUIRE(r);
    REQUIRE(d.elements.size() == 4);
    osm::mergeElements(d);
    REQUIRE(d.elements.size() == 3);
    CHECK(d.elements[0].tag("ref") == "12");
    CHECK(d.elements[0].tag("name") == "\xC5\x81" "azienki \"A\"");
    CHECK(d.elements[1].nodes.size() == 3);
    CHECK(d.elements[2].members.at(0).ref == 7);
    CHECK(osm::asciiName("\xC5\x81\xC3\xB3" "d\xC5\xBA Kaliska") == "Lodz Kaliska");
    CHECK(osm::slugName(" D\xC4\x85" "browa  G\xC3\xB3rnicza ") == "dabrowa_gornicza");
}

TEST_CASE("GeoJSON polygon round trip") {
    osm::PolygonFile p;
    p.name = "B\xC4\x99" "dzin";
    p.lonLat = {{19.1, 50.3}, {19.2, 50.3}, {19.2, 50.4}};
    p.exits = {{"N", "Dabrowa"}};
    auto back = osm::parsePolygonGeoJson(osm::formatPolygonGeoJson(p));
    REQUIRE(back);
    CHECK(back.value().lonLat.size() == 3);
    CHECK(back.value().name == p.name);
    CHECK(back.value().exits.at(0).second == "Dabrowa");
}

TEST_CASE("generator: Bedzin from the stored OSM extract loads as a station") {
    const std::vector<std::filesystem::path> files{kOsm / "bedzin.json.gz", kOsm / "bedzin_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "bedzin.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    in.exitNames = poly.value().exits;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    const auto gen = osm::generateStation(data.value(), in);
    auto st = world::parseStationFile(gen.text);
    REQUIRE_MESSAGE(st, (st ? "" : st.error().message));
    CHECK(st.value().net.segments().size() > 200);
    CHECK(st.value().connectors.size() >= 2);
    CHECK(st.value().platforms.size() > 10);
    CHECK(st.value().scenery.buildings.size() > 1000);
    for (const auto& c : st.value().connectors) CHECK(world::validateConnector(st.value().net, c).empty());

    SUBCASE("regeneration keeps manual edits") {
        const std::string base = osm::canonicalStation(gen.text).value();
        std::string current = withoutLine(base, "bld ");
        current += "prop barrel 1.00 2.00 0.0\nveg 0.0 0.00 0.00 10.00 0.00 10.00 10.00\n";
        auto merged = osm::mergeRegenerated(base, current, gen.text);
        REQUIRE(merged);
        CHECK(merged.value().added == 2);
        CHECK(merged.value().removed == 1);
        CHECK_FALSE(merged.value().keptTrack);
        auto lines = [](std::string_view t) {
            std::vector<std::string> out;
            for (usize a = 0; a < t.size();) {
                usize b = t.find('\n', a);
                if (b == std::string_view::npos) b = t.size();
                if (b > a && t[a] != '#') out.emplace_back(t.substr(a, b - a));
                a = b + 1;
            }
            std::sort(out.begin(), out.end());
            return out;
        };
        CHECK(lines(merged.value().text) == lines(osm::canonicalStation(current).value()));
    }
    SUBCASE("tracks edited by hand are kept whole") {
        const std::string base = osm::canonicalStation(gen.text).value();
        const std::string current = withoutLine(base, "b ");
        auto merged = osm::mergeRegenerated(base, current, gen.text);
        REQUIRE(merged);
        CHECK(merged.value().keptTrack);
    }
}
