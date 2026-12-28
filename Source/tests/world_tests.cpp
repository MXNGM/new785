#include "te/core/binary_io.hpp"
#include "te/world/station_file.hpp"
#include "te/world/tile_file.hpp"

#include <doctest/doctest.h>

using namespace te;

namespace {
world::TileData sampleTile() {
    world::TileData tile;
    const auto a = tile.track.addSegment(rail::CubicCurve::straight({0, 0, 0}, {0, 0, 50}));
    const auto b = tile.track.addSegment(rail::CubicCurve::straight({0, 0, 50}, {0, 0, 90}));
    tile.track.connect({a, rail::End::Finish}, {b, rail::End::Start});
    return tile;
}
} // namespace

TEST_CASE("tile file round trip") {
    const auto bytes = world::encodeTile(sampleTile());
    auto back = world::decodeTile(bytes);
    REQUIRE(back);
    CHECK(back.value().track.segments().size() == 2);
    CHECK(back.value().track.totalLength() == doctest::Approx(90.0));
}

TEST_CASE("tile file skips unknown sections and rejects broken files") {
    auto bytes = world::encodeTile(sampleTile());
    // Append an unknown section and bump the section count (offset 8).
    ByteWriter extra;
    extra.write(u32{0x58595A57}); // "WZYX"
    extra.write(u32{7});
    extra.write(u64{3});
    extra.write(u8{1});
    extra.write(u8{2});
    extra.write(u8{3});
    bytes.insert(bytes.end(), extra.bytes().begin(), extra.bytes().end());
    bytes[8] = 2;
    CHECK(world::decodeTile(bytes));

    auto cut = bytes;
    cut.resize(20);
    CHECK_FALSE(world::decodeTile(cut));
    auto wrongMagic = bytes;
    wrongMagic[0] = 'X';
    CHECK_FALSE(world::decodeTile(wrongMagic));
}

TEST_CASE("station file: round trip with a switch, heights, gauge, start and platforms; old 2D form") {
    world::StationFile st;
    st.name = "Test Stacja";
    const auto a = st.net.addSegment(rail::CubicCurve::straight({0, 0, 0}, {100, 1, 0}), 0.785);
    const auto b = st.net.addSegment(rail::CubicCurve::straight({100, 1, 0}, {200, 2, 0}), 0.785);
    const auto c = st.net.addSegment(rail::CubicCurve::hermite({100, 1, 0}, {1, 0.01, 0}, {190, 1, 20}, {1, 0, 0}), 0.785);
    const auto d = st.net.addSegment(rail::CubicCurve::straight({-50, 0, 0}, {0, 0, 0}), 1.435);
    const auto sw = st.net.addSwitch({a, rail::End::Finish}, {b, rail::End::Start}, {c, rail::End::Start});
    st.net.setSwitchNumber(sw, 7);
    st.net.connect({d, rail::End::Finish}, {a, rail::End::Start});
    st.start = {b, 12.5, -1};
    st.platforms.push_back({1, 2, 3, 4, 5});

    auto back = world::parseStationFile(world::formatStationFile(st));
    REQUIRE(back);
    const world::StationFile& r = back.value();
    CHECK(r.name == "Test Stacja");
    REQUIRE(r.net.segments().size() == 4);
    CHECK(r.net.segment(a).gauge == doctest::Approx(0.785));
    CHECK(r.net.segment(d).gauge == doctest::Approx(1.435));
    CHECK(r.net.segment(b).curve.controlPoints()[3].y == doctest::Approx(2.0));
    CHECK(r.net.totalLength() == doctest::Approx(st.net.totalLength()).epsilon(1e-6));
    REQUIRE(r.net.nodes().size() == st.net.nodes().size());
    int switches = 0;
    for (const rail::TrackNode& n : r.net.nodes()) {
        if (n.kind == rail::NodeKind::Switch) {
            ++switches;
            CHECK(n.number == 7);
        }
    }
    CHECK(switches == 1);
    CHECK(r.start.segment == b);
    CHECK(r.start.s == doctest::Approx(12.5));
    CHECK(r.start.direction == -1);
    REQUIRE(r.platforms.size() == 1);
    CHECK(r.platforms[0].width == doctest::Approx(5.0));

    auto old = world::parseStationFile("station X\ns 0 0 10 0 20 0 30 0\nt 0 1\norigin 50 19\n");
    REQUIRE(old);
    CHECK(old.value().net.segment(0).gauge == doctest::Approx(1.435));
    CHECK_FALSE(world::parseStationFile("s 0 0 10 0 20 0 30 0\nbogus 1\n"));
    CHECK_FALSE(world::parseStationFile("j 0 1 1 0\n"));
}

#include "te/world/platform.hpp"
#include "te/world/tile_file.hpp"

TEST_CASE("platforms: stored in the tile, clearance from the track, picking") {
    using namespace te::world;
    TileData tile;
    tile.track.addSegment(te::rail::CubicCurve::straight({0, 0, 0}, {100, 0, 0}), 1.435);
    tile.platforms.push_back({10, 5, 60, 5, 4.0, 0.96});
    tile.platforms.push_back({10, 2, 60, 2, 3.0, 0.76});
    const auto back = decodeTile(encodeTile(tile));
    REQUIRE(back.ok());
    REQUIRE(back.value().platforms.size() == 2);
    CHECK(back.value().platforms[0].height == doctest::Approx(0.96));
    CHECK(back.value().platforms[1].width == doctest::Approx(3.0));

    const TileData& t = back.value();
    CHECK(platformClear(t.track, t.platforms[0]));      // near edge 3 m from the axis
    CHECK_FALSE(platformClear(t.track, t.platforms[1])); // edge 0.5 m from the axis
    CHECK(findPlatform(t.platforms, 30.0, 5.5) == 0);
    CHECK(findPlatform(t.platforms, 30.0, 40.0) == -1);
}

#include "te/world/mods.hpp"

TEST_CASE("mods: consist file and turnout prefabs") {
    const auto consist = te::world::parseConsistFile("# default\ntrain sm42 w w\ncut w\n");
    REQUIRE(consist.ok());
    CHECK(consist.value().train.size() == 3);
    CHECK(consist.value().cut.size() == 1);
    CHECK_FALSE(te::world::parseConsistFile("bogus x\n").ok());

    const auto list = te::world::parseTurnoutFile("turnout 1435 190 9 Rz_190-1:9\nturnout 1435 1200 18.5 Rz_1200-1:18,5\n");
    REQUIRE(list.ok());
    REQUIRE(list.value().size() == 2);
    CHECK(list.value()[0].name == "Rz 190-1:9");
    CHECK(list.value()[0].type().angle == doctest::Approx(std::atan(1.0 / 9.0)));
    CHECK(list.value()[1].gauge == doctest::Approx(1.435));
    const auto again = te::world::parseTurnoutFile(te::world::formatTurnout(list.value()[1]));
    REQUIRE(again.ok());
    CHECK(again.value()[0].ratio == doctest::Approx(18.5));
    CHECK_FALSE(te::world::parseTurnoutFile("turnout 1435 20 9 too_tight\n").ok());
}

TEST_CASE("station file: track numbers and buffer stops") {
    const auto st = te::world::parseStationFile("s 0 0 10 0 20 0 30 0\nt 0 12a\nb 0 1\n");
    REQUIRE(st.ok());
    CHECK(st.value().net.segment(0).number == 12);
    CHECK(st.value().net.segment(0).bufferStop[1]);
    const auto again = te::world::parseStationFile(te::world::formatStationFile(st.value()));
    REQUIRE(again.ok());
    CHECK(again.value().net.segment(0).number == 12);
    CHECK(again.value().net.segment(0).bufferStop[1]);
}

#include "te/world/connector.hpp"
#include "te/world/scenery.hpp"

namespace {
// Two 50 m connector tracks heading out towards +x (the right one at z = 4), joined inside to a 20 m segment.
world::StationFile connectorStation() {
    world::StationFile st;
    const auto inner = st.net.addSegment(rail::CubicCurve::straight({-20, 0.45, 0}, {0, 0.45, 0}), 1.435);
    const auto a = st.net.addSegment(rail::CubicCurve::straight({0, 0.45, 0}, {50, 0.45, 0}), 1.435);
    st.net.addSegment(rail::CubicCurve::straight({0, 0.45, 4}, {50, 0.45, 4}), 1.435);
    st.net.connect({inner, rail::End::Finish}, {a, rail::End::Start});
    return st;
}
} // namespace

TEST_CASE("station file: scenery and connectors round trip, bad records rejected") {
    world::StationFile st = connectorStation();
    st.scenery.ground.push_back({{{0, 0}, {100, 0}, {100, 80}, {0, 80}}});
    st.scenery.roads.push_back({7.5, {{1, 2}, {30, 40}, {60, 40}}});
    st.scenery.buildings.push_back({12.25, {{10, 10}, {20, 10}, {20, 18}}});
    st.scenery.buildings.push_back({5.5, {{30, 10}, {40, 10}, {40, 18}, {30, 18}}, 2.75});
    st.scenery.fences.push_back({1, {{0, 90}, {50, 90}}});
    st.scenery.props.push_back({"dumpster", 12.5, 20.0, 1.5707963267948966});
    st.scenery.zones.push_back({25.0, {{0, 0}, {60, 0}, {60, 50}}});
    st.scenery.zones.push_back({0.0, {{5, 5}, {15, 5}, {15, 15}, {5, 15}}});
    for (int i = 0; i < 40; ++i) st.scenery.trees.push_back({i * 1.5, 70.0, static_cast<u8>(i % 3)});
    st.connectors.push_back({"Dabrowa Gornicza", 2, {rail::EndRef{1, rail::End::Finish}, rail::EndRef{2, rail::End::Finish}}});
    st.connectors.push_back({"Siding", 1, {rail::EndRef{0, rail::End::Start}, rail::EndRef{}}});

    const auto back = world::parseStationFile(world::formatStationFile(st));
    REQUIRE(back);
    const world::StationFile& r = back.value();
    REQUIRE(r.scenery.ground.size() == 1);
    CHECK(r.scenery.ground[0].points.size() == 4);
    CHECK(r.scenery.ground[0].points[2].z == doctest::Approx(80.0));
    REQUIRE(r.scenery.roads.size() == 1);
    CHECK(r.scenery.roads[0].width == doctest::Approx(7.5));
    CHECK(r.scenery.roads[0].points.size() == 3);
    REQUIRE(r.scenery.buildings.size() == 2);
    CHECK(r.scenery.buildings[0].height == doctest::Approx(12.25));
    CHECK(r.scenery.buildings[0].points.size() == 3);
    CHECK(r.scenery.buildings[0].roof == 0.0);
    CHECK(r.scenery.buildings[1].roof == doctest::Approx(2.75));
    REQUIRE(r.scenery.fences.size() == 1);
    CHECK(r.scenery.fences[0].kind == 1);
    CHECK(r.scenery.fences[0].points.size() == 2);
    REQUIRE(r.scenery.zones.size() == 2);
    CHECK(r.scenery.zones[0].density == doctest::Approx(25.0));
    CHECK(r.scenery.zones[0].points.size() == 3);
    CHECK(r.scenery.zones[1].density == 0.0);
    CHECK(world::pointInPolygon(r.scenery.zones[1].points, 10.0, 10.0));
    CHECK_FALSE(world::pointInPolygon(r.scenery.zones[1].points, 20.0, 10.0));
    REQUIRE(r.scenery.props.size() == 1);
    CHECK(r.scenery.props[0].model == "dumpster");
    CHECK(r.scenery.props[0].yaw == doctest::Approx(1.5707963).epsilon(1e-3));
    REQUIRE(r.scenery.trees.size() == 40);
    int variants[3] = {};
    double sumX = 0.0;
    for (const world::Tree& t : r.scenery.trees) {
        ++variants[t.variant];
        sumX += t.x;
    }
    CHECK(variants[0] == 14);
    CHECK(variants[2] == 13);
    CHECK(sumX == doctest::Approx(39 * 40 / 2 * 1.5));
    REQUIRE(r.connectors.size() == 2);
    CHECK(r.connectors[0].name == "Dabrowa Gornicza");
    CHECK(r.connectors[0].tracks == 2);
    CHECK(r.connectors[0].ends[1] == rail::EndRef{2, rail::End::Finish});
    CHECK(r.connectors[1].tracks == 1);
    CHECK(r.connectors[1].ends[0] == rail::EndRef{0, rail::End::Start});
    CHECK(world::formatStationFile(r) == world::formatStationFile(st));

    const auto closed = world::parseStationFile("s 0 0 10 0 20 0 30 0\nground 0 0 10 0 10 10 0 0\n");
    REQUIRE(closed);
    CHECK(closed.value().scenery.ground[0].points.size() == 3);

    const std::string track = "s 0 0 10 0 20 0 30 0\n";
    for (const char* bad : {"ground 0 0 10 0\n", "ground 0 0 10 0 10\n", "ground 0 0 10 0 10 x\n", "road 0 0 0 10 0\n",
                            "road 6 0 0\n", "bld 0 0 0 10 0 10 10\n", "bld 9 0 0 10 0\n", "tree 4 1 1\n", "tree 0\n",
                            "tree -1 1 1\n", "house 5 0 0 0 10 0 10 10\n", "fence 5 0 0 1 1\n", "veg 10 0 0 1 1\n", "wire 6 0 0\n", "wire -1 0 0 1 1\n", "veg -1 0 0 9 0 9 9\n", "veg 900 0 0 9 0 9 9\n", "fence 0 0 0\n", "prop\n", "prop x 1\n", "c 3 X 0 1 0 0 0 1\n", "c 1 X 1 1\n", "c 2 X 0 1\n", "c 1 X 0 1 0 0\n",
                            "c 1 X 0 2\n"}) {
        CAPTURE(bad);
        CHECK_FALSE(world::parseStationFile(track + bad));
    }
}

TEST_CASE("connector validation") {
    const world::StationFile st = connectorStation();
    const rail::EndRef a{1, rail::End::Finish};
    const rail::EndRef b{2, rail::End::Finish};
    CHECK(world::validateConnector(st.net, {"Ok", 2, {a, b}}).empty());
    CHECK(world::validateConnector(st.net, {"One", 1, {a, {}}}).empty());
    CHECK(world::validateConnector(st.net, {"One back", 1, {rail::EndRef{2, rail::End::Start}, {}}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Swapped", 2, {b, a}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Joined end", 1, {rail::EndRef{1, rail::End::Start}, {}}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Too short", 1, {rail::EndRef{0, rail::End::Start}, {}}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Same", 2, {a, a}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Opposite", 2, {a, rail::EndRef{2, rail::End::Start}}}).empty());
    CHECK_FALSE(world::validateConnector(st.net, {"Bad", 3, {a, b}}).empty());

    world::StationFile other = connectorStation();
    other.net.addSegment(rail::CubicCurve::straight({0, 0.45, 4.5}, {50, 0.45, 4.5}), 1.435);
    other.net.addSegment(rail::CubicCurve::straight({2, 0.45, 4}, {52, 0.45, 4}), 1.435);
    other.net.addSegment(rail::CubicCurve::hermite({0, 0.45, 10}, {1, 0, 0}, {49.9, 0.45, 12}, {1, 0, 0.05}), 1.435);
    CHECK_FALSE(world::validateConnector(other.net, {"Wide", 2, {a, rail::EndRef{3, rail::End::Finish}}}).empty());
    CHECK_FALSE(world::validateConnector(other.net, {"Shifted", 2, {a, rail::EndRef{4, rail::End::Finish}}}).empty());
    CHECK_FALSE(world::validateConnector(other.net, {"Curved", 1, {rail::EndRef{5, rail::End::Finish}, {}}}).empty());
}

TEST_CASE("polygon triangulation") {
    auto check = [](std::vector<world::Point2> poly) {
        const auto idx = world::triangulatePolygon(poly);
        REQUIRE(idx.size() == (poly.size() - 2) * 3);
        double sum = 0.0;
        for (usize i = 0; i < idx.size(); i += 3) {
            const world::Point2 tri[3] = {poly[idx[i]], poly[idx[i + 1]], poly[idx[i + 2]]};
            const double area = world::polygonArea(tri);
            CHECK(area > 0.0);
            sum += area;
        }
        CHECK(sum == doctest::Approx(std::abs(world::polygonArea(poly))));
    };
    check({{0, 0}, {10, 0}, {12, 5}, {6, 9}, {-1, 6}});
    check({{0, 0}, {20, 0}, {20, 5}, {5, 5}, {5, 15}, {0, 15}});
    check({{0, 15}, {5, 15}, {5, 5}, {20, 5}, {20, 0}, {0, 0}});
    check({{0, 0}, {0, 10}, {10, 10}, {10, 0}});
    CHECK(world::polygonArea(std::vector<world::Point2>{{0, 0}, {0, 10}, {10, 10}, {10, 0}}) == doctest::Approx(-100.0));
    CHECK(world::triangulatePolygon(std::vector<world::Point2>{{0, 0}, {1, 1}}).empty());
}

TEST_CASE("generated stations: load, track valid, connectors valid") {
    const std::filesystem::path dir = std::filesystem::path(TE_SOURCE_DIR) / "assets" / "mods" / "stations";
    for (const char* name : {"bedzin.stn", "dabrowa_gornicza.stn", "lazy_lc.stn"}) {
        CAPTURE(name);
        const auto st = te::world::loadStationFile(dir / name);
        REQUIRE(st.ok());
        CHECK(st.value().net.validate().empty());
        CHECK_FALSE(st.value().scenery.empty());
        CHECK(st.value().connectors.size() >= 2);
        for (const te::world::Connector& c : st.value().connectors) {
            CAPTURE(c.name);
            CHECK(te::world::validateConnector(st.value().net, c).empty());
        }
    }
}

TEST_CASE("ground paint: strokes, erasing and the station file") {
    using namespace te::world;
    std::vector<PaintCell> paint;
    const std::array<Point2, 2> line{{{0.0, 0.0}, {10.0, 0.0}}};
    CHECK(paintStroke(paint, line, 1.0, 4) > 0);
    CHECK(std::all_of(paint.begin(), paint.end(), [](const PaintCell& c) { return c.material == 4; }));
    CHECK(std::is_sorted(paint.begin(), paint.end(), [](const PaintCell& a, const PaintCell& b) { return a.z != b.z ? a.z < b.z : a.x < b.x; }));
    const usize cells = paint.size();
    CHECK(cells >= 20);
    const std::array<Point2, 1> dot{{{5.0, 0.0}}};
    CHECK(paintStroke(paint, dot, 1.0, 1) > 0);
    CHECK(paint.size() == cells);
    CHECK(paintStroke(paint, dot, 1.0, 1) == 0);
    StationFile st;
    st.net.addSegment(te::rail::CubicCurve::straight({0, 0.45, 50}, {30, 0.45, 50}), 1.435);
    st.scenery.paint = paint;
    const std::string text = formatStationFile(st);
    CHECK(text.find("gp 4 ") != std::string::npos);
    auto back = parseStationFile(text);
    REQUIRE_MESSAGE(back, (back ? std::string() : back.error().message + " | " + text));
    CHECK(back.value().scenery.paint == paint);
    auto twice = parseStationFile("s 0 50 10 50 20 50 30 50\ngp 1 0 0 3\ngp 3 0 1 1\n");
    REQUIRE(twice);
    REQUIRE(twice.value().scenery.paint.size() == 3);
    CHECK(twice.value().scenery.paint[1].material == 3);
    CHECK(paintStroke(paint, line, 3.0, 0) > 0);
    CHECK(paint.empty());
}

#include "te/world/world_file.hpp"

namespace {
// Straight station track along -z: 150 m line, then the connector tracks (50 m) ending at z = -200.
te::world::StationFile lineStation(int tracks) {
    using namespace te::world;
    StationFile st;
    st.name = tracks == 2 ? "Double" : "Single";
    for (int i = 0; i < tracks; ++i) {
        const double x = tracks == 2 ? (i == 0 ? -2.0 : 2.0) : 0.0;
        const auto a = st.net.addSegment(te::rail::CubicCurve::straight({x, 0.45, 0.0}, {x, 0.45, -150.0}), 1.435);
        const auto b = st.net.addSegment(te::rail::CubicCurve::straight({x, 0.45, -150.0}, {x, 0.45, -200.0}), 1.435);
        st.net.connect({a, te::rail::End::Finish}, {b, te::rail::End::Start});
    }
    Connector c;
    c.name = "North";
    c.tracks = tracks;
    c.ends[0] = {1, te::rail::End::Finish};
    if (tracks == 2) c.ends[1] = {3, te::rail::End::Finish};
    st.connectors.push_back(c);
    st.start = {0, 50.0, -1};
    return st;
}
} // namespace

TEST_CASE("world file: parse and format") {
    using namespace te::world;
    World w;
    w.name = "Zagłębie test";
    w.tiles = {{"bedzin", {0.0, 0.0, 0.0}}, {"dabrowa_gornicza", {1200.5, -30.25, 90.0}}};
    w.links = {{0, 1, 1, 0}};
    const auto back = parseWorld(formatWorld(w));
    REQUIRE(back);
    CHECK(back.value().name == w.name);
    REQUIRE(back.value().tiles.size() == 2);
    CHECK(back.value().tiles[1].station == "dabrowa_gornicza");
    CHECK(back.value().tiles[1].place.x == doctest::Approx(1200.5));
    CHECK(back.value().tiles[1].place.yawDeg == doctest::Approx(90.0));
    REQUIRE(back.value().links.size() == 1);
    CHECK(back.value().links[0].connectorA == 1);
    CHECK_FALSE(parseWorld("tile a 0 0 0\n"));
    CHECK_FALSE(parseWorld("world 1\nlink 0 0 1 0\n"));
}

TEST_CASE("world: two tiles snapped connector to connector make one network") {
    using namespace te::world;
    for (int tracks : {1, 2}) {
        const StationFile a = lineStation(tracks);
        const StationFile b = lineStation(tracks);
        const auto place = snapPlacement(a, 0, b, 0);
        REQUIRE(place);
        CHECK(std::abs(std::abs(place.value().yawDeg) - 180.0) < 1e-6);
        World w;
        w.tiles = {{"a", {}}, {"b", place.value()}};
        w.links = {{0, 0, 1, 0}};
        auto world = assembleWorld(w, {a, b});
        REQUIRE_MESSAGE(world, (world ? std::string() : world.error().message));
        const auto& net = world.value().net;
        CHECK(net.validate().empty());
        CHECK(net.segments().size() == static_cast<std::size_t>(4 * tracks));
        CHECK(world.value().openConnectors.empty());
        te::rail::TrackPosition pos{0, 10.0, -1};
        pos.direction = 1;
        const auto r = net.advance(pos, 300.0);
        CHECK_FALSE(r.blocked);
        CHECK(r.position.segment >= static_cast<te::rail::SegmentId>(2 * tracks));
    }
}

TEST_CASE("world: a double and a single connector are joined through a turnout") {
    using namespace te::world;
    const StationFile a = lineStation(2);
    const StationFile b = lineStation(1);
    const auto place = snapPlacement(a, 0, b, 0);
    REQUIRE(place);
    World w;
    w.tiles = {{"a", {}}, {"b", place.value()}};
    w.links = {{0, 0, 1, 0}};
    auto world = assembleWorld(w, {a, b});
    REQUIRE_MESSAGE(world, (world ? std::string() : world.error().message));
    const auto& net = world.value().net;
    const auto problems = net.validate();
    CHECK_MESSAGE(problems.empty(), (problems.empty() ? std::string() : problems.front()));
    const auto switches = std::count_if(net.nodes().begin(), net.nodes().end(), [](const te::rail::TrackNode& n) { return n.kind == te::rail::NodeKind::Switch; });
    CHECK(switches == 1);
    for (te::rail::SegmentId from : {te::rail::SegmentId{0}, te::rail::SegmentId{2}}) {
        te::world::AssembledWorld& aw = world.value();
        for (const auto& n : aw.net.nodes()) {
            if (n.kind == te::rail::NodeKind::Switch) {
                const auto id = static_cast<te::rail::NodeId>(&n - aw.net.nodes().data());
                aw.net.setSwitch(id, from == 0 ? te::rail::SwitchState::Diverging : te::rail::SwitchState::Straight);
            }
        }
        const auto r = aw.net.advance({from, 10.0, 1}, 380.0);
        CHECK_FALSE(r.blocked);
        CHECK(r.position.segment >= aw.tiles[1].firstSegment);
        CHECK(r.position.segment < aw.tiles[1].firstSegment + aw.tiles[1].segmentCount);
    }
}

TEST_CASE("world: Będzin and Dąbrowa Górnicza joined at their shared connector") {
    using namespace te::world;
    const std::filesystem::path dir = std::filesystem::path(TE_SOURCE_DIR) / "assets" / "mods" / "stations";
    auto a = loadStationFile(dir / "bedzin.stn");
    auto b = loadStationFile(dir / "dabrowa_gornicza.stn");
    REQUIRE(a);
    REQUIRE(b);
    auto findExit = [](const StationFile& s, std::string_view name) {
        for (std::size_t i = 0; i < s.connectors.size(); ++i) {
            if (s.connectors[i].name.find(name) != std::string::npos) return i;
        }
        return s.connectors.size();
    };
    const std::size_t ca = std::min(findExit(a.value(), "Dąbrowa"), findExit(a.value(), "Dabrowa"));
    const std::size_t cb = std::min(findExit(b.value(), "Będzin"), findExit(b.value(), "Bedzin"));
    REQUIRE(ca < a.value().connectors.size());
    REQUIRE(cb < b.value().connectors.size());
    const auto place = snapPlacement(a.value(), ca, b.value(), cb);
    REQUIRE(place);
    World w;
    w.tiles = {{"bedzin", {}}, {"dabrowa_gornicza", place.value()}};
    w.links = {{0, ca, 1, cb}};
    auto world = assembleWorld(w, {a.value(), b.value()});
    REQUIRE_MESSAGE(world, (world ? std::string() : world.error().message));
    const std::size_t before = a.value().net.validate().size() + b.value().net.validate().size();
    CHECK(world.value().net.validate().size() <= before);
    CHECK(world.value().openConnectors.size() == a.value().connectors.size() + b.value().connectors.size() - 2);
}

TEST_CASE("world: auto placed tile follows its link") {
    using namespace te::world;
    auto w = parseWorld("world 1\ntile a auto\ntile b auto\nlink 0 0 1 0\n");
    REQUIRE(w);
    CHECK(w.value().tiles[1].autoPlace);
    CHECK(formatWorld(w.value()).find("tile b auto") != std::string::npos);
    auto world = assembleWorld(w.value(), {lineStation(2), lineStation(2)});
    REQUIRE_MESSAGE(world, (world ? std::string() : world.error().message));
    CHECK(world.value().net.validate().empty());
    CHECK(world.value().places[1].z == doctest::Approx(-400.0));
    CHECK_FALSE(assembleWorld(parseWorld("world 1\ntile a auto\ntile b auto\n").value(), {lineStation(1), lineStation(1)}));
}

TEST_CASE("station file: prop with optional height and diameter") {
    const std::string nl(1, '\n');
    auto st = world::parseStationFile("station X" + nl + "s 0 0 10 0 20 0 30 0" + nl + "prop c_chimney 1.00 2.00 0.0 50.0 4.0" + nl + "prop bench 3.00 4.00 90.0" + nl);
    REQUIRE(st);
    REQUIRE(st.value().scenery.props.size() == 2);
    CHECK(st.value().scenery.props[0].height == doctest::Approx(50.0));
    CHECK(st.value().scenery.props[0].diameter == doctest::Approx(4.0));
    CHECK(st.value().scenery.props[1].height == 0.0);
    const std::string text = world::formatStationFile(st.value());
    CHECK(text.find("prop c_chimney 1.00 2.00 0.0 50.0 4.0") != std::string::npos);
    CHECK(text.find("prop bench 3.00 4.00 90.0" + nl) != std::string::npos);
    CHECK_FALSE(world::parseStationFile("s 0 0 10 0 20 0 30 0" + nl + "prop c_chimney 1 2 0 50" + nl));
}

TEST_CASE("station file: building class suffix") {
    const std::string nl(1, '\n');
    auto st = world::parseStationFile("station X" + nl + "s 0 0 10 0 20 0 30 0" + nl + "bld.industrial 9 0 0 10 0 10 10 0 10" + nl + "house.house 5 2 0 0 10 0 10 10 0 10" + nl + "bld 4 0 0 5 0 5 5" + nl);
    REQUIRE(st);
    REQUIRE(st.value().scenery.buildings.size() == 3);
    CHECK(st.value().scenery.buildings[0].cls == "industrial");
    CHECK(st.value().scenery.buildings[1].cls == "house");
    CHECK(st.value().scenery.buildings[1].roof > 0.0);
    CHECK(st.value().scenery.buildings[2].cls.empty());
    const std::string text = world::formatStationFile(st.value());
    CHECK(text.find("bld.industrial 9.00 ") != std::string::npos);
    CHECK(text.find("house.house 5.00 2.00 ") != std::string::npos);
    CHECK(text.find("bld 4.00 ") != std::string::npos);
}
