#include "demo_sim.hpp"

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
