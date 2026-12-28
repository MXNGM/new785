#include "te/osm/nmt.hpp"
#include "te/osm/osm_data.hpp"
#include "te/osm/pbf.hpp"
#include "te/osm/station_generator.hpp"
#include "te/osm/station_merge.hpp"
#include "te/rail/curve_builders.hpp"
#include "te/world/station_file.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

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

TEST_CASE("generator: land use paints concrete (industrial) and the new materials load") {
    const std::vector<std::filesystem::path> files{kOsm / "bedzin.json.gz", kOsm / "bedzin_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "bedzin.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    const auto gen = osm::generateStation(data.value(), in);
    CHECK(gen.text.find("gp 6 ") != std::string::npos);
    auto st = world::parseStationFile(gen.text);
    REQUIRE(st);
    bool concrete = false;
    for (const auto& c : st.value().scenery.paint) concrete = concrete || c.material == 6;
    CHECK(concrete);
    CHECK(world::kPaintMaterials == 7);
}

TEST_CASE("generator: building:colour picks a wall tint written after @ in the class") {
    const std::vector<std::filesystem::path> files{kOsm / "bedzin.json.gz", kOsm / "bedzin_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "bedzin.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    in.buildingClasses = "tall 20 flat building=yes,house,residential,apartments,industrial,retail\n";
    osm::OsmData tinted = data.value();
    std::size_t n = 0;
    for (osm::Element& e : tinted.elements) {
        if (e.type == osm::ElementType::Way && e.tag("barrier") == "fence") {
            for (auto& kv : e.tags) {
                if (kv.first == "barrier") kv.second = "hedge";
            }
        }
        if (e.type == osm::ElementType::Way && !e.tag("building").empty()) {
            e.tags.emplace_back("building:colour", n % 2 ? "red" : "#e8c860");
            e.tags.emplace_back(n % 3 == 0 ? "roof:material" : "roof:colour", n % 3 == 0 ? "slate" : "#c05030");
            ++n;
        }
    }
    const auto gen = osm::generateStation(tinted, in);
    CHECK(gen.text.find("@b84a3a") != std::string::npos);
    CHECK(gen.text.find("@e8c860") != std::string::npos);
    CHECK(gen.text.find("^slate") != std::string::npos);
    CHECK(gen.text.find("^tiles_red") != std::string::npos);
    CHECK(gen.text.find("prop c_roof_") != std::string::npos);
    const bool dormerOrSkylight = gen.text.find("prop c_roof_dormer") != std::string::npos || gen.text.find("prop c_roof_skylight") != std::string::npos;
    CHECK(dormerOrSkylight);
    CHECK(gen.text.find("fence 4 ") != std::string::npos);
    auto st = world::parseStationFile(gen.text);
    REQUIRE(st);
    int liftedProps = 0;
    for (const auto& p : st.value().scenery.props) liftedProps += p.elevation > 0.0 ? 1 : 0;
    CHECK(liftedProps > 0);
    bool tintedClass = false;
    for (const auto& b : st.value().scenery.buildings) tintedClass = tintedClass || b.cls.find('@') != std::string::npos;
    CHECK(tintedClass);
}

TEST_CASE("generator: building walls stay off the road surface") {
    const std::vector<std::filesystem::path> files{kOsm / "bedzin.json.gz", kOsm / "bedzin_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "bedzin.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    auto st = world::parseStationFile(osm::generateStation(data.value(), in).text);
    REQUIRE(st);
    const auto segDist = [](world::Point2 p, world::Point2 a, world::Point2 b) {
        const double dx = b.x - a.x, dz = b.z - a.z;
        const double len2 = dx * dx + dz * dz;
        const double t = len2 > 0.0 ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / len2, 0.0, 1.0) : 0.0;
        return std::hypot(p.x - (a.x + t * dx), p.z - (a.z + t * dz));
    };
    int inside = 0;
    for (const auto& b : st.value().scenery.buildings) {
        for (const auto& p : b.points) {
            for (const auto& r : st.value().scenery.roads) {
                for (std::size_t i = 1; i < r.points.size(); ++i) {
                    if (segDist(p, r.points[i - 1], r.points[i]) < r.width / 2 - 0.05) ++inside;
                }
            }
        }
    }
    CHECK(inside == 0);
}

TEST_CASE("generator: courtyard buildings become one ring with a bridge to the hole") {
    const std::vector<std::filesystem::path> files{kOsm / "dabrowa_gornicza.json.gz", kOsm / "dabrowa_gornicza_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "dabrowa_gornicza.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    in.buildingClasses = "tall 20 flat building=yes,house,residential,apartments,industrial,retail,commercial,public,school,church\n";
    auto st = world::parseStationFile(osm::generateStation(data.value(), in).text);
    REQUIRE(st);
    int bridged = 0;
    for (const auto& b : st.value().scenery.buildings) {
        bool repeated = false;
        for (std::size_t i = 0; i < b.points.size() && !repeated; ++i) {
            for (std::size_t j = i + 2; j < b.points.size(); ++j) {
                if (std::hypot(b.points[i].x - b.points[j].x, b.points[i].z - b.points[j].z) < 0.02) repeated = true;
            }
        }
        bridged += repeated ? 1 : 0;
    }
    CHECK(bridged > 0);
}

TEST_CASE("generator: a building mapped as a multipolygon relation is built, one with a big courtyard is skipped") {
    const std::vector<std::filesystem::path> files{kOsm / "bedzin.json.gz", kOsm / "bedzin_barriers.json.gz"};
    auto data = osm::loadOsmFiles(files);
    REQUIRE(data);
    auto poly = osm::loadPolygonGeoJson(kOsm / "bedzin.geojson");
    REQUIRE(poly);
    osm::GeneratorInput in;
    in.ringLonLat = poly.value().lonLat;
    in.name = poly.value().name;
    std::tie(in.lat0, in.lon0) = osm::polygonOrigin(in.ringLonLat);
    const auto countBuildings = [&](const osm::OsmData& d) {
        auto st = world::parseStationFile(osm::generateStation(d, in).text);
        REQUIRE(st);
        return st.value().scenery.buildings.size();
    };
    const std::size_t plain = countBuildings(data.value());
    osm::OsmData moved = data.value();
    std::size_t made = 0;
    for (std::size_t i = 0; i < moved.elements.size() && made < 40; ++i) {
        osm::Element& w = moved.elements[i];
        if (w.type != osm::ElementType::Way || w.tag("building").empty() || w.nodes.size() < 4 || w.nodes.front() != w.nodes.back()) continue;
        osm::Element rel;
        rel.type = osm::ElementType::Relation;
        rel.id = 900000000 + static_cast<std::int64_t>(made);
        rel.hasMembers = true;
        rel.tags = {{"type", "multipolygon"}};
        for (const auto& kv : w.tags) rel.tags.push_back(kv);
        rel.members.push_back({osm::ElementType::Way, w.id, "outer"});
        w.tags.clear();
        moved.elements.push_back(std::move(rel));
        ++made;
    }
    REQUIRE(made > 0);
    CHECK(countBuildings(moved) == plain);
}

namespace {
std::string pbVarint(std::uint64_t v) {
    std::string s;
    while (v >= 0x80) {
        s += static_cast<char>((v & 0x7f) | 0x80);
        v >>= 7;
    }
    s += static_cast<char>(v);
    return s;
}
std::uint64_t pbZig(std::int64_t v) { return (static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63); }
std::string pbLen(unsigned field, const std::string& body) { return pbVarint(field << 3 | 2) + pbVarint(body.size()) + body; }
std::string pbInt(unsigned field, std::uint64_t v) { return pbVarint(field << 3) + pbVarint(v); }
std::string pbPackedZig(const std::vector<std::int64_t>& v, bool delta) {
    std::string s;
    std::int64_t prev = 0;
    for (const auto x : v) {
        s += pbVarint(pbZig(delta ? x - prev : x));
        prev = x;
    }
    return s;
}
std::string pbPackedU(const std::vector<std::uint64_t>& v) {
    std::string s;
    for (const auto x : v) s += pbVarint(x);
    return s;
}
std::string zlibStored(const std::string& raw) {
    std::string s = "\x78\x01";
    s += '\x01';
    s += static_cast<char>(raw.size() & 0xff);
    s += static_cast<char>(raw.size() >> 8);
    s += static_cast<char>(~raw.size() & 0xff);
    s += static_cast<char>((~raw.size() >> 8) & 0xff);
    s += raw;
    s += std::string(4, '\0');
    return s;
}
std::string pbfBlob(const std::string& block) {
    const std::string blob = pbInt(2, block.size()) + pbLen(3, zlibStored(block));
    const std::string head = pbLen(1, "OSMData") + pbInt(3, blob.size());
    std::string out;
    for (int i = 3; i >= 0; --i) out += static_cast<char>((head.size() >> (8 * i)) & 0xff);
    return out + head + blob;
}
std::int64_t pbRaw(double deg) { return static_cast<std::int64_t>(std::llround(deg * 1e9 / 100.0)); }
} // namespace

TEST_CASE("pbf: dense nodes, ways, relations, missing nodes and the area filter") {
    std::string st;
    for (const char* s : {"", "railway", "rail", "switch", "platform", "building", "yes", "stop"}) st += pbLen(1, s);
    const std::vector<std::pair<double, double>> lonLat{{18.999, 49.999}, {19.001, 49.999}, {19.001, 50.001}, {18.999, 50.001}};
    const std::vector<std::pair<std::int64_t, std::pair<double, double>>> pts{
        {1, {19.0, 50.0}}, {2, {19.0005, 50.0}}, {3, {19.1, 50.0}}, {4, {19.5, 50.5}}, {5, {19.5, 50.501}}};
    std::vector<std::int64_t> ids, lats, lons;
    for (const auto& [id, p] : pts) {
        ids.push_back(id);
        lons.push_back(pbRaw(p.first));
        lats.push_back(pbRaw(p.second));
    }
    const std::string dense = pbLen(1, pbPackedZig(ids, true)) + pbLen(8, pbPackedZig(lats, true)) + pbLen(9, pbPackedZig(lons, true)) +
                              pbLen(10, pbPackedZig({0, 1, 3, 0, 0, 0, 0}, false));
    const std::string wayA = pbInt(1, 10) + pbLen(2, pbPackedU({1})) + pbLen(3, pbPackedU({2})) + pbLen(8, pbPackedZig({1, 2, 3}, true));
    const std::string wayB = pbInt(1, 11) + pbLen(2, pbPackedU({5})) + pbLen(3, pbPackedU({6})) + pbLen(8, pbPackedZig({4, 5}, true));
    const std::string rel = pbInt(1, 20) + pbLen(2, pbPackedU({1})) + pbLen(3, pbPackedU({4})) + pbLen(8, pbPackedZig({7}, false)) +
                            pbLen(9, pbPackedZig({10}, true)) + pbLen(10, pbPackedU({1}));
    const std::string block1 = pbLen(1, st) + pbLen(2, pbLen(2, dense));
    const std::string block2 = pbLen(1, st) + pbLen(2, pbLen(3, wayA) + pbLen(3, wayB) + pbLen(4, rel));
    const auto path = std::filesystem::temp_directory_path() / "te_test.osm.pbf";
    {
        std::ofstream out(path, std::ios::binary);
        const std::string bytes = pbfBlob(block1) + pbfBlob(block2);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    auto r = osm::readPbf(path, osm::osmBoxes(lonLat));
    std::filesystem::remove(path);
    REQUIRE(r.ok());
    const auto& el = r.value().elements;
    const auto find = [&](osm::ElementType t, std::int64_t id) -> const osm::Element* {
        for (const auto& e : el) {
            if (e.type == t && e.id == id) return &e;
        }
        return nullptr;
    };
    const auto* n2 = find(osm::ElementType::Node, 2);
    REQUIRE(n2);
    CHECK(n2->tag("railway") == "switch");
    CHECK(n2->lon == doctest::Approx(19.0005).epsilon(1e-7));
    CHECK(find(osm::ElementType::Node, 1));
    const auto* n3 = find(osm::ElementType::Node, 3);
    REQUIRE(n3);
    CHECK(n3->lon == doctest::Approx(19.1).epsilon(1e-7));
    const auto* w = find(osm::ElementType::Way, 10);
    REQUIRE(w);
    CHECK(w->nodes == std::vector<std::int64_t>{1, 2, 3});
    CHECK(w->tag("railway") == "rail");
    CHECK_FALSE(find(osm::ElementType::Way, 11));
    CHECK_FALSE(find(osm::ElementType::Node, 4));
    const auto* rl = find(osm::ElementType::Relation, 20);
    REQUIRE(rl);
    REQUIRE(rl->members.size() == 1);
    CHECK(rl->members[0].ref == 10);
    CHECK(rl->members[0].role == "stop");
}

TEST_CASE("NMT: PL-1992 projection, GeoTIFF from GUGiK, terrain grid") {
    const auto [e0, n0] = osm::lonLatToPl1992(19.0, 52.0);
    CHECK(e0 == doctest::Approx(500000.0).epsilon(1e-9));
    CHECK(n0 == doctest::Approx(459309.21).epsilon(1e-7));
    const auto [es, ns] = osm::lonLatToPl1992(15.73986, 50.73612);
    CHECK(es == doctest::Approx(270035.79).epsilon(1e-6));
    CHECK(ns == doctest::Approx(323862.22).epsilon(1e-6));

    osm::NmtRequest req;
    req.e0 = 637000.0;
    req.n0 = 487000.0;
    req.e1 = 637300.0;
    req.n1 = 487300.0;
    std::ifstream in(std::filesystem::path(TE_SOURCE_DIR) / "tests" / "data" / "nmt_60.tif", std::ios::binary);
    REQUIRE(in);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto raster = osm::parseNmtTiff({reinterpret_cast<const u8*>(bytes.data()), bytes.size()}, req);
    REQUIRE(raster);
    CHECK(raster.value().w == 60);
    CHECK(raster.value().h == 60);
    float lo = 1e9f, hi = -1e9f;
    for (const float v : raster.value().v) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    CHECK(lo == doctest::Approx(109.18f).epsilon(0.001));
    CHECK(hi == doctest::Approx(116.44f).epsilon(0.001));
    CHECK(std::isnan(raster.value().at(636000.0, 487100.0)));
    CHECK_FALSE(osm::parseNmtTiff({reinterpret_cast<const u8*>("<html>"), 6}, req));

    const auto terrain = osm::buildTerrain(raster.value(), 52.23328822, 21.00896065, -100.0, -100.0, 100.0, 100.0);
    REQUIRE(terrain);
    const world::Terrain& t = terrain.value();
    CHECK_FALSE(t.empty());
    CHECK(t.at(0.0, 0.0) == doctest::Approx(0.0).epsilon(0.05));
    for (const float v : t.h) CHECK(std::abs(v) < 12.f);
    CHECK_FALSE(osm::buildTerrain(raster.value(), 50.0, 15.0, -100.0, -100.0, 100.0, 100.0));

    osm::GeoBox box{52.2320, 21.0075, 52.2346, 21.0105};
    const osm::NmtRequest r = osm::nmtRequest(box);
    CHECK(r.url.find("GetCoverage") != std::string::npos);
    CHECK(r.width >= 2);
    CHECK(r.width <= 1200);
    CHECK(r.e1 - r.e0 == doctest::Approx(r.width * ((r.e1 - r.e0) / r.width)));
}

TEST_CASE("generator writes terrain records and the station file keeps them") {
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
    in.terrain.x0 = -16.0;
    in.terrain.z0 = -8.0;
    in.terrain.cell = 8.0;
    in.terrain.nx = 5;
    in.terrain.nz = 3;
    in.terrain.h = {0.f, 0.5f, 1.f, 1.5f, 2.f, 0.f, 0.5f, 1.f, 1.5f, 2.f, -1.f, 0.f, 1.f, 2.f, 3.f};
    const auto gen = osm::generateStation(data.value(), in);
    CHECK(gen.text.find("hm -16.0 -8.0 8.00 5 3") != std::string::npos);
    const auto st = world::parseStationFile(gen.text);
    REQUIRE(st);
    const world::Terrain& t = st.value().scenery.terrain;
    REQUIRE_FALSE(t.empty());
    for (int k = 0; k < t.nz; ++k) {
        for (int i = 0; i < t.nx; ++i) CHECK(std::abs(t.node(i, k)) <= std::abs(in.terrain.node(i, k)) + 1e-6);
    }
    REQUIRE_FALSE(st.value().scenery.signalBoxes.empty());
    CHECK(st.value().scenery.signalBoxes[0].name == "B");
    double steepest = 0.0;
    for (const auto& seg : st.value().net.segments()) {
        const auto c = seg.curve.controlPoints();
        double len = 0.0;
        for (usize k = 0; k < 3; ++k) len += std::hypot(c[k + 1].x - c[k].x, c[k + 1].z - c[k].z);
        if (len > 1.0) steepest = std::max(steepest, std::abs(c[3].y - c[0].y) / len);
    }
    CHECK(steepest <= 0.0251);
    const auto again = world::parseStationFile(world::formatStationFile(st.value()));
    REQUIRE(again);
    CHECK(again.value().scenery.terrain.h == t.h);
}
