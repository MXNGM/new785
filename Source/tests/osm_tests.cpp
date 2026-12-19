#include "te/osm/osm_data.hpp"
#include "te/osm/station_generator.hpp"
#include "te/osm/station_merge.hpp"
#include "te/rail/curve_builders.hpp"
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
    CHECK(!st.value().scenery.paint.empty());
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
    SUBCASE("track edits merge per segment") {
        const std::string base = osm::canonicalStation(gen.text).value();
        world::StationFile cur = world::parseStationFile(base).value();
        const usize segments = cur.net.segments().size();
        rail::SegmentId victim = rail::kInvalidId;
        for (rail::SegmentId i = 0; i < segments && victim == rail::kInvalidId; ++i) {
            const auto& s = cur.net.segment(i);
            const bool used = std::any_of(cur.connectors.begin(), cur.connectors.end(), [&](const world::Connector& c) {
                return c.ends[0].segment == i || (c.tracks == 2 && c.ends[1].segment == i);
            });
            auto plain = [&](rail::NodeId n) { return n == rail::kInvalidId || cur.net.node(n).kind == rail::NodeKind::Joint; };
            if (!used && i != cur.start.segment && plain(s.nodes[0]) && plain(s.nodes[1])) victim = i;
        }
        REQUIRE(victim != rail::kInvalidId);
        cur.net.removeSegment(victim);
        if (cur.start.segment > victim && cur.start.segment != rail::kInvalidId) --cur.start.segment;
        for (auto& c : cur.connectors) {
            for (auto& e : c.ends) {
                if (e.segment != rail::kInvalidId && e.segment > victim) --e.segment;
            }
        }
        int stopsBefore = 0;
        for (const auto& s : cur.net.segments()) stopsBefore += s.bufferStop[0] + s.bufferStop[1];
        cur.net.addSegment(rail::CubicCurve::straight({5000, 0.45, 5000}, {5100, 0.45, 5000}), rail::kGauge1435);
        for (rail::SegmentId i = 0; i < cur.net.segments().size(); ++i) {
            if (cur.net.segment(i).bufferStop[1]) {
                cur.net.setBufferStop({i, rail::End::Finish}, false);
                break;
            }
            if (cur.net.segment(i).bufferStop[0]) {
                cur.net.setBufferStop({i, rail::End::Start}, false);
                break;
            }
        }
        auto merged = osm::mergeRegenerated(base, world::formatStationFile(cur), gen.text);
        REQUIRE(merged);
        CHECK_FALSE(merged.value().keptTrack);
        CHECK(merged.value().segmentsRemoved == 1);
        CHECK(merged.value().segmentsAdded == 1);
        auto st2 = world::parseStationFile(merged.value().text);
        REQUIRE(st2);
        CHECK(st2.value().net.segments().size() == segments);
        CHECK(st2.value().net.validate().empty());
        int stopsAfter = 0;
        for (const auto& s : st2.value().net.segments()) stopsAfter += s.bufferStop[0] + s.bufferStop[1];
        CHECK(stopsAfter == stopsBefore - 1);
        CHECK(st2.value().connectors.size() == cur.connectors.size());
        int switchesCur = 0, switchesMerged = 0;
        for (const auto& n : cur.net.nodes()) switchesCur += n.kind == rail::NodeKind::Switch;
        for (const auto& n : st2.value().net.nodes()) switchesMerged += n.kind == rail::NodeKind::Switch;
        CHECK(switchesMerged == switchesCur);
    }
}

TEST_CASE("generator: building classes file changes default heights") {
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
    const auto plain = osm::generateStation(data.value(), in);
    in.buildingClasses = "tall 40 flat building=yes,house,residential,apartments,industrial,retail\n";
    const auto tall = osm::generateStation(data.value(), in);
    auto st = world::parseStationFile(tall.text);
    REQUIRE(st);
    CHECK(tall.text != plain.text);
    CHECK(tall.text.find("bld.tall 40 ") != std::string::npos);
}
