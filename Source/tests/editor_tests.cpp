#include "demo_sim.hpp"
#include "vegetation.hpp"

#include "te/rail/station_layout.hpp"

#include <doctest/doctest.h>

#include <cmath>

using namespace game;
using P = glm::dvec3;

namespace {
struct Editor {
    DemoSim sim;
    CommandQueue queue;
    Editor() {
        te::rail::TrackNetwork net;
        const auto a = net.addSegment(te::rail::CubicCurve::straight({0, kTrackHeight, 0}, {600, kTrackHeight, 0}), 1.435);
        net.addSegment(te::rail::CubicCurve::straight({0, kTrackHeight, -4.75}, {600, kTrackHeight, -4.75}), 1.435);
        sim.resetTrack(std::move(net), te::rail::TrackPosition{a, 550.0, 1});
    }
    void apply(const Command& c) {
        queue.push(sim.currentTick() + 1, 0, c);
        sim.tick(1.0 / 60.0, queue);
    }
    const te::rail::TrackNetwork& track() const { return sim.track(); }
    int switches() const {
        int n = 0;
        for (const auto& node : track().nodes()) n += node.kind == te::rail::NodeKind::Switch;
        return n;
    }
};
const TurnoutGeometry kRz190{190.0, std::atan(1.0 / 9.0)};
} // namespace

TEST_CASE("editor commands: crossover, ladder, numbers, buffer stops, handles, reshape, custom turnout") {
    Editor e;
    e.apply(CrossoverCommand{P(100, kTrackHeight, 0), true, false, 4.75, kRz190});
    CHECK(e.sim.lastEditError().empty());
    CHECK(e.switches() == 2);
    CHECK(e.track().validate().empty());

    e.apply(LadderCommand{P(300, kTrackHeight, 0), false, false, 3, 4.75, 120.0, kRz190});
    CHECK(e.sim.lastEditError().empty());
    CHECK(e.switches() == 5);
    CHECK(e.track().validate().empty());
    for (const auto& n : e.track().nodes()) {
        if (n.kind == te::rail::NodeKind::Switch) CHECK(n.number > 0);
    }

    e.apply(SetTrackNumberCommand{P(500, kTrackHeight, 0), 1});
    const auto hit = e.track().nearest({500, 0, 0}, 0.5);
    REQUIRE(hit);
    CHECK(e.track().segment(hit->segment).number == 1);
    const auto lengths = te::rail::trackLengths(e.track(), e.track().trackRun(hit->segment));
    CHECK(lengths.useful < lengths.total);

    e.apply(BufferStopCommand{P(600, kTrackHeight, 0), true});
    const auto end = e.track().nearest({599.9, 0, 0}, 0.5);
    REQUIRE(end);
    CHECK(e.track().segment(end->segment).bufferStop[1]);

    e.apply(MoveEndCommand{P(600, kTrackHeight, -4.75), P(620, kTrackHeight, -4.75)});
    CHECK(e.sim.lastEditError().empty());
    CHECK(e.track().nearest({619.9, 0, -4.75}, 0.2).has_value());

    e.apply(ReshapeSegmentCommand{P(200, kTrackHeight, 0), 50.0, 0.0, true});
    CHECK(e.sim.lastEditError() == "reshape: both ends are connected");

    // Custom turnout (typed-in values) and the limits.
    e.apply(AddSwitchCommand{P(450, kTrackHeight, -4.75), true, false, TurnoutGeometry{1200.0, std::atan(1.0 / 18.5)}});
    CHECK(e.sim.lastEditError().empty());
    e.apply(AddSwitchCommand{P(400, kTrackHeight, -4.75), true, false, TurnoutGeometry{20.0, std::atan(1.0 / 9.0)}});
    CHECK_FALSE(e.sim.lastEditError().empty());

    e.apply(EditUndoCommand{});
    e.apply(EditUndoCommand{});
    CHECK(e.track().validate().empty());
}

TEST_CASE("editor: reshape a track with a free end") {
    Editor e;
    e.apply(ReshapeSegmentCommand{P(300, kTrackHeight, -4.75), 200.0, 300.0, true});
    CHECK(e.sim.lastEditError().empty());
    const auto& seg = e.track().segment(1);
    CHECK(seg.curve.length() == doctest::Approx(200.0).epsilon(0.002));
    CHECK(seg.curve.position(seg.curve.length()).z < -4.75 - 10.0); // turned left (towards -z)
}

TEST_CASE("editor: props are placed and deleted by commands") {
    Editor e;
    const te::u64 v0 = e.sim.propVersion();
    AddPropCommand add;
    const std::string name = "dumpster";
    std::copy(name.begin(), name.end(), add.model.begin());
    add.x = 10.0;
    add.z = 20.0;
    add.yaw = 1.0;
    e.apply(add);
    REQUIRE(e.sim.props().size() == 1);
    CHECK(e.sim.props()[0].model == "dumpster");
    CHECK(e.sim.props()[0].yaw == doctest::Approx(1.0));
    CHECK(e.sim.propVersion() > v0);
    AddPropCommand bad;
    const std::string path = "../x";
    std::copy(path.begin(), path.end(), bad.model.begin());
    e.apply(bad);
    CHECK(e.sim.props().size() == 1);
    e.apply(DeletePropCommand{30.0, 20.0});
    CHECK(e.sim.props().size() == 1);
    e.apply(DeletePropCommand{10.5, 20.5});
    CHECK(e.sim.props().empty());
}

TEST_CASE("editor: vegetation zones by commands, trees from the hash") {
    Editor e;
    AddVegetationZoneCommand add;
    add.density = 100.0;
    add.count = 4;
    add.points[0] = {0.0, 100.0};
    add.points[1] = {200.0, 100.0};
    add.points[2] = {200.0, 300.0};
    add.points[3] = {0.0, 300.0};
    e.apply(add);
    REQUIRE(e.sim.zones().size() == 1);
    AddVegetationZoneCommand clearing = add;
    clearing.density = 0.0;
    clearing.points[2] = {200.0, 150.0};
    clearing.points[3] = {0.0, 150.0};
    e.apply(clearing);
    REQUIRE(e.sim.zones().size() == 2);
    AddVegetationZoneCommand bad = add;
    bad.count = 2;
    e.apply(bad);
    CHECK(e.sim.zones().size() == 2);

    te::world::Scenery scenery;
    scenery.roads.push_back({6.0, {{-10, 250}, {210, 250}}});
    const auto trees = zoneTrees(e.sim.zones(), scenery, e.track(), e.sim.platforms());
    const auto again = zoneTrees(e.sim.zones(), scenery, e.track(), e.sim.platforms());
    REQUIRE(trees.size() == again.size());
    CHECK(trees.size() > 1500); // 100/ha x10 over ~3 ha minus the clearing and the road
    CHECK(trees.size() < 3200);
    for (std::size_t i = 0; i < trees.size(); ++i) {
        CHECK(trees[i].x == again[i].x);
        CHECK(trees[i].z >= 150.0);                   // none in the clearing
        CHECK(std::abs(trees[i].z - 250.0) > 3.0);    // clear of the road
    }

    e.apply(SetZoneDensityCommand{50.0, 120.0, 30.0});
    CHECK(e.sim.zones()[1].density == doctest::Approx(30.0));
    e.apply(DeleteVegetationZoneCommand{50.0, 120.0});
    REQUIRE(e.sim.zones().size() == 1);
    CHECK(e.sim.zones()[0].density == doctest::Approx(100.0));
}

TEST_CASE("editor: fences are drawn as polylines and deleted by commands") {
    Editor e;
    const te::u64 v0 = e.sim.fenceVersion();
    AddFenceCommand add;
    add.kind = 3;
    add.count = 3;
    add.points[0] = {0.0, 50.0};
    add.points[1] = {20.0, 50.0};
    add.points[2] = {20.0, 70.0};
    e.apply(add);
    REQUIRE(e.sim.fences().size() == 1);
    CHECK(e.sim.fences()[0].kind == 3);
    CHECK(e.sim.fences()[0].points.size() == 3);
    CHECK(e.sim.fenceVersion() > v0);
    AddFenceCommand bad = add;
    bad.kind = 7;
    e.apply(bad);
    CHECK(e.sim.fences().size() == 1);
    e.apply(DeleteFenceCommand{40.0, 60.0});
    CHECK(e.sim.fences().size() == 1);
    e.apply(DeleteFenceCommand{21.0, 60.0});
    CHECK(e.sim.fences().empty());
}

TEST_CASE("editor: a buffer stop goes on the nearest free end, not the first one within reach") {
    Editor e;
    e.apply(BufferStopCommand{P(600, kTrackHeight, -4.2), true});
    CHECK(e.sim.lastEditError().empty());
    CHECK_FALSE(e.track().segment(0).bufferStop[1]);
    CHECK(e.track().segment(1).bufferStop[1]);
}

TEST_CASE("controller: negative positions work the independent brake only where the loco has them") {
    Editor e;
    if (!e.sim.hasVehicle()) return;
    const int brakeNotches = e.sim.cabVehicleState()->def.brakeNotches;
    e.apply(SetThrottleCommand{-3});
    if (brakeNotches == 0) {
        CHECK(e.sim.train().controls.notch == 0);
        CHECK(e.sim.train().controls.air.independent == 0.0);
    } else {
        CHECK(e.sim.train().controls.notch == -std::min(3, brakeNotches));
        CHECK(e.sim.train().controls.air.independent > 0.0);
    }
    e.apply(SetThrottleCommand{2});
    CHECK(e.sim.train().controls.air.independent == 0.0);
}

TEST_CASE("editor: undo and redo cover platforms and props, the track stays") {
    Editor e;
    const te::u64 tv = e.sim.trackVersion();
    e.apply(AddPlatformCommand{50.0, -10.0, 150.0, -10.0, 4.0, 0.76});
    REQUIRE(e.sim.platforms().size() == 1);
    AddPropCommand add;
    const std::string name = "dumpster";
    std::copy(name.begin(), name.end(), add.model.begin());
    add.x = 10.0;
    add.z = 20.0;
    e.apply(add);
    REQUIRE(e.sim.props().size() == 1);
    e.apply(EditUndoCommand{});
    CHECK(e.sim.props().empty());
    CHECK(e.sim.platforms().size() == 1);
    e.apply(EditUndoCommand{});
    CHECK(e.sim.platforms().empty());
    CHECK(e.sim.trackVersion() == tv);
    e.apply(EditRedoCommand{});
    CHECK(e.sim.platforms().size() == 1);
    CHECK(e.sim.props().empty());
    e.apply(EditRedoCommand{});
    CHECK(e.sim.props().size() == 1);
}

TEST_CASE("editor: a node is turned in place by the handles command") {
    Editor e;
    e.apply(MoveEndCommand{{600, kTrackHeight, 0}, {600, kTrackHeight, 0}, 10.0});
    const auto& c = e.track().segment(0).curve;
    const glm::dvec3 t = c.tangent(c.length());
    CHECK(glm::degrees(std::atan2(t.z, t.x)) == doctest::Approx(10.0).epsilon(0.01));
    CHECK(e.track().endPosition({0, te::rail::End::Finish}).x == doctest::Approx(600.0));
    e.apply(EditUndoCommand{});
    const auto& u = e.track().segment(0).curve;
    CHECK(u.tangent(u.length()).z == doctest::Approx(0.0));
}

TEST_CASE("editor: map buildings, roads and trees are moved, turned and deleted by commands") {
    Editor e;
    te::world::Building b;
    b.points = {{100, 20}, {110, 20}, {110, 30}, {100, 30}};
    te::world::Road r;
    r.width = 6.0;
    r.points = {{0, 60}, {200, 60}};
    e.sim.resetObjects({r}, {b}, {{50.0, 40.0, 0}});
    e.apply(MoveObjectCommand{105, 25, 10, 0, 90});
    REQUIRE(e.sim.buildings().size() == 1);
    CHECK(e.sim.buildings()[0].points[0].x == doctest::Approx(120.0));
    CHECK(e.sim.buildings()[0].points[0].z == doctest::Approx(20.0));
    e.apply(MoveObjectCommand{50.5, 40.5, 0, 5, 0});
    CHECK(e.sim.trees()[0].z == doctest::Approx(45.0));
    e.apply(DeleteObjectCommand{80, 62});
    CHECK(e.sim.roads().empty());
    e.apply(DeleteObjectCommand{80, 90});
    CHECK(!e.sim.lastEditError().empty());
    e.apply(EditUndoCommand{});
    CHECK(e.sim.roads().size() == 1);
    e.apply(EditUndoCommand{});
    e.apply(EditUndoCommand{});
    CHECK(e.sim.buildings()[0].points[0].x == doctest::Approx(100.0));
    CHECK(e.sim.trees()[0].z == doctest::Approx(40.0));
}

TEST_CASE("editor: a crossover between two tracks on a curve") {
    using namespace te::rail;
    TrackNetwork net;
    const glm::dvec3 dir(1, 0, 0);
    const glm::dvec3 a0(0, kTrackHeight, 0), b0(0, kTrackHeight, -4.75);
    const CurvePlan pa = planTrack(a0, dir, endOfTrack(a0, dir, 300.0, 600.0, true));
    const CurvePlan pb = planTrack(b0, dir, endOfTrack(b0, dir, 300.0 * 595.25 / 600.0, 595.25, true));
    REQUIRE(pa.valid);
    REQUIRE(pb.valid);
    SegmentId first = 0;
    for (std::size_t i = 0; i < pa.pieces.size(); ++i) {
        const SegmentId id = net.addSegment(pa.pieces[i], kGauge1435);
        if (i == 0) first = id;
        else net.connect({id - 1, End::Finish}, {id, End::Start});
    }
    for (std::size_t i = 0; i < pb.pieces.size(); ++i) {
        const SegmentId id = net.addSegment(pb.pieces[i], kGauge1435);
        if (i > 0) net.connect({id - 1, End::Finish}, {id, End::Start});
    }
    DemoSim sim;
    CommandQueue queue;
    sim.resetTrack(std::move(net), TrackPosition{first, 250.0, 1});
    const glm::dvec3 at = sim.track().segment(first).curve.position(80.0);
    queue.push(sim.currentTick() + 1, 0, CrossoverCommand{at, true, false, 4.75, kRz190});
    sim.tick(1.0 / 60.0, queue);
    INFO(sim.lastEditError());
    CHECK(sim.lastEditError().empty());
    int switches = 0;
    for (const auto& n : sim.track().nodes()) switches += n.kind == NodeKind::Switch;
    CHECK(switches == 2);
    CHECK(sim.track().validate().empty());
    const auto inner = sim.track().nearest(endOfTrack(b0, dir, 230.0, 595.25, true), 0.5);
    REQUIRE(inner);
    queue.push(sim.currentTick() + 1, 0, CrossoverCommand{sim.track().segment(inner->segment).curve.position(inner->s), false, false, 4.75, kRz190});
    sim.tick(1.0 / 60.0, queue);
    INFO(sim.lastEditError());
    CHECK(sim.lastEditError().empty());
    switches = 0;
    for (const auto& n : sim.track().nodes()) switches += n.kind == NodeKind::Switch;
    CHECK(switches == 4);
    CHECK(sim.track().validate().empty());
}

TEST_CASE("editor: ground paint strokes are commands with undo") {
    Editor e;
    PaintStrokeCommand cmd;
    cmd.points[0] = {0.f, 20.f};
    cmd.points[1] = {20.f, 20.f};
    cmd.count = 2;
    cmd.radius = 2.f;
    cmd.material = 3;
    e.apply(cmd);
    CHECK(!e.sim.paint().empty());
    e.apply(EditUndoCommand{});
    CHECK(e.sim.paint().empty());
    e.apply(EditRedoCommand{});
    CHECK(!e.sim.paint().empty());
}
