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
