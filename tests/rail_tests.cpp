#include "te/rail/supported_gauges.hpp"
#include "te/rail/track_network.hpp"

#include <doctest/doctest.h>

#include <numbers>

using namespace te::rail;
using P = glm::dvec3;

TEST_CASE("Curve arc length: straight and quarter circle") {
    const CubicCurve line = CubicCurve::straight({0, 0, 0}, {30, 0, 40});
    CHECK(line.isStraight());
    CHECK(line.length() == doctest::Approx(50.0).epsilon(1e-9));
    CHECK(line.position(25.0).x == doctest::Approx(15.0));

    const CubicCurve arc = CubicCurve::arcXZ({0, 0, 0}, 100.0, 0.0, std::numbers::pi / 2);
    CHECK_FALSE(arc.isStraight());
    // Bezier approximation of a circle is within ~0.03% of the true length.
    CHECK(arc.length() == doctest::Approx(50.0 * std::numbers::pi).epsilon(5e-4));
    // Arc-length parameterization: equal s steps give equal chord lengths.
    const double d1 = glm::length(arc.position(10.0) - arc.position(0.0));
    const double d2 = glm::length(arc.position(80.0) - arc.position(70.0));
    CHECK(d1 == doctest::Approx(d2).epsilon(1e-3));
    CHECK(glm::length(arc.tangent(40.0)) == doctest::Approx(1.0));
}

namespace {
// A --- switch --- B (straight)
//             \--- C (diverging)
struct Fixture {
    TrackNetwork net;
    SegmentId a, b, c;
    NodeId sw;
    Fixture() {
        a = net.addSegment(CubicCurve::straight({0, 0, 0}, {0, 0, 100}));
        b = net.addSegment(CubicCurve::straight({0, 0, 100}, {0, 0, 200}));
        c = net.addSegment(CubicCurve::hermite({0, 0, 100}, {0, 0, 1}, {4, 0, 130}, {0, 0, 1}));
        sw = net.addSwitch({a, End::Finish}, {b, End::Start}, {c, End::Start});
    }
};
} // namespace

TEST_CASE("advance follows switch state and keeps direction") {
    Fixture f;
    CHECK(f.net.validate().empty());
    const TrackPosition start{f.a, 90.0, 1};

    auto r = f.net.advance(start, 30.0);
    CHECK(r.position.segment == f.b);
    CHECK(r.position.s == doctest::Approx(20.0));
    CHECK(r.position.direction == 1);

    f.net.setSwitch(f.sw, SwitchState::Diverging);
    r = f.net.advance(start, 30.0);
    CHECK(r.position.segment == f.c);
    CHECK(r.position.s == doctest::Approx(20.0));

    // Trailing move from the diverging branch back onto A, backwards.
    r = f.net.advance(r.position, -30.0);
    CHECK(r.position.segment == f.a);
    CHECK(r.position.s == doctest::Approx(90.0));
    CHECK(r.position.direction == 1);
}

TEST_CASE("advance stops at an open track end") {
    Fixture f;
    const auto r = f.net.advance({f.b, 50.0, 1}, 80.0);
    CHECK(r.blocked);
    CHECK(r.position.segment == f.b);
    CHECK(r.position.s == doctest::Approx(100.0));
    CHECK(r.unused == doctest::Approx(30.0));
}

TEST_CASE("advance through a reversed joint flips segment direction") {
    TrackNetwork net;
    const auto a = net.addSegment(CubicCurve::straight({0, 0, 0}, {0, 0, 10}));
    const auto b = net.addSegment(CubicCurve::straight({0, 0, 20}, {0, 0, 10})); // drawn the other way
    net.connect({a, End::Finish}, {b, End::Finish});
    CHECK(net.validate().empty());
    const auto r = net.advance({a, 5.0, 1}, 8.0);
    CHECK(r.position.segment == b);
    CHECK(r.position.s == doctest::Approx(7.0));
    CHECK(r.position.direction == -1);
    CHECK(net.facing(r.position).z == doctest::Approx(1.0)); // still moving north
    // And back again.
    const auto back = net.advance(r.position, -8.0);
    CHECK(back.position.segment == a);
    CHECK(back.position.s == doctest::Approx(5.0));
}

TEST_CASE("validate reports gaps and kinks") {
    TrackNetwork net;
    const auto a = net.addSegment(CubicCurve::straight({0, 0, 0}, {0, 0, 10}));
    const auto b = net.addSegment(CubicCurve::straight({1, 0, 10}, {11, 0, 10})); // 1 m gap + 90 deg kink
    net.connect({a, End::Finish}, {b, End::Start});
    CHECK(net.validate().size() == 2);
}

#include "te/core/binary_io.hpp"
#include "te/rail/curve_builders.hpp"
#include "te/rail/track_io.hpp"

TEST_CASE("split keeps geometry and topology") {
    Fixture f;
    const double lenA = f.net.segment(f.a).curve.length();
    const auto r = f.net.splitSegment(f.a, 40.0);
    CHECK(f.net.validate().empty());
    CHECK(f.net.segment(r.first).curve.length() == doctest::Approx(40.0).epsilon(1e-4));
    CHECK(f.net.segment(r.second).curve.length() == doctest::Approx(lenA - 40.0).epsilon(1e-4));
    // Driving across the new joint and on through the switch still works.
    const auto moved = f.net.advance({r.first, 30.0, 1}, 80.0);
    CHECK(moved.position.segment == f.b);
    CHECK(moved.position.s == doctest::Approx(10.0).epsilon(1e-3));
}

TEST_CASE("removing a switch branch turns the switch into a joint") {
    Fixture f;
    f.net.removeSegment(f.c); // diverging branch; ids after c are renumbered (none here)
    CHECK(f.net.validate().empty());
    REQUIRE(f.net.nodes().size() == 1);
    CHECK(f.net.node(0).kind == NodeKind::Joint);
    CHECK(f.net.advance({f.a, 90.0, 1}, 30.0).position.segment == f.b);
    // Removing the common side drops the node: both branches get free ends.
    Fixture g;
    g.net.removeSegment(g.a);
    CHECK(g.net.nodes().empty());
    CHECK(g.net.freeEnds().size() == 4);
}

TEST_CASE("insertSwitch: facing move follows the points, trailing move returns") {
    TrackNetwork net;
    const auto s0 = net.addSegment(CubicCurve::straight({0, 0, 0}, {0, 0, 200}));
    const P p(0, 0, 100);
    const NodeId sw = net.insertSwitch(s0, 100.0, false, turnoutBranch(p, {0, 0, 1}, true, standardTurnout(kGauge785)));
    CHECK(net.validate().empty());
    CHECK(net.node(sw).kind == NodeKind::Switch);
    net.setSwitch(sw, SwitchState::Diverging);
    const auto r = net.advance({s0, 90.0, 1}, 15.0);
    const SegmentId branch = net.node(sw).ends[2].segment;
    CHECK(r.position.segment == branch);
    const auto ahead = net.nodeAhead({s0, 90.0, 1}, 50.0, true);
    REQUIRE(ahead);
    CHECK(ahead->node == sw);
    CHECK(ahead->distance == doctest::Approx(10.0).epsilon(1e-3));
}

TEST_CASE("anchor keeps a vehicle on the diverging track near the points (teleport bug)") {
    TrackNetwork net;
    const auto s0 = net.addSegment(CubicCurve::straight({0, 0, 0}, {0, 0, 200}));
    const NodeId sw = net.insertSwitch(s0, 100.0, false, turnoutBranch({0, 0, 100}, {0, 0, 1}, true, standardTurnout(kGauge785)));
    const SegmentId branch = net.node(sw).ends[2].segment;
    // 1.5 m past the points the branch is ~2 cm from the straight track.
    const TrackPosition onBranch{branch, 1.5, 1};
    const TrackAnchor anchor = makeAnchor(net, onBranch);
    // An unrelated edit renumbers nothing here, but forces re-resolution.
    net.addSegment(CubicCurve::straight({500, 0, 0}, {500, 0, 50}));
    const auto back = resolveAnchor(net, anchor);
    REQUIRE(back);
    CHECK(back->segment == branch);
    CHECK(back->s == doctest::Approx(1.5));
    // After a removal that renumbers segments, it still resolves to the branch geometry.
    net.removeSegment(0);
    const auto again = resolveAnchor(net, anchor);
    REQUIRE(again);
    CHECK(net.segment(again->segment).curve.controlPoints() == anchor.curve);
}

TEST_CASE("planTrack: tangent arc through the target, limits enforced") {
    const P p0(0, 5, 0), dir(0, 0, 1), target(30, 0, 60);
    const CurvePlan plan = planTrack(p0, dir, target);
    REQUIRE(plan.valid);
    const CubicCurve& last = plan.pieces.back();
    const P end = last.position(last.length());
    CHECK(end.x == doctest::Approx(30.0).epsilon(1e-6));
    CHECK(end.z == doctest::Approx(60.0).epsilon(1e-6));
    CHECK(end.y == doctest::Approx(5.0)); // height of the start is kept
    CHECK(glm::dot(plan.pieces.front().tangent(0.0), dir) == doctest::Approx(1.0));
    CHECK_FALSE(planTrack(p0, dir, {10, 0, -5}).valid);   // would need > 180 deg
    CHECK_FALSE(planTrack(p0, dir, {12, 0, 8}).valid);    // radius ~10 m < 25 m
    CHECK(planTrack(p0, {}, {0, 0, 50}).pieces.front().isStraight());
}

TEST_CASE("track serialization round trip") {
    Fixture f;
    f.net.setSwitch(f.sw, SwitchState::Diverging);
    f.net.setSwitchNumber(f.sw, 14);
    CHECK(f.net.nextSwitchNumber() == 15);
    const auto bytes = serializeTrack(f.net);
    auto back = deserializeTrack(bytes);
    REQUIRE(back);
    const TrackNetwork& t = back.value();
    REQUIRE(t.segments().size() == 3);
    REQUIRE(t.nodes().size() == 1);
    CHECK(t.node(0).state == SwitchState::Diverging);
    CHECK(t.node(0).number == 14);
    CHECK(t.segment(f.c).curve.controlPoints() == f.net.segment(f.c).curve.controlPoints());
    CHECK(t.validate().empty());
    auto cut = bytes;
    cut.resize(cut.size() - 3);
    CHECK_FALSE(deserializeTrack(cut));
}

TEST_CASE("advance reports crossings; trailing against the set route is a run-through") {
    Fixture f; // switch set straight
    std::vector<NodeCrossing> crossings;
    // From the diverging branch back towards A (trailing move).
    const auto r = f.net.advance({f.c, 10.0, -1}, 20.0, &crossings);
    CHECK(r.position.segment == f.a);
    REQUIRE(crossings.size() == 1);
    CHECK(crossings[0].node == f.sw);
    CHECK(f.net.isRunThrough(crossings[0].from));
    f.net.setSwitch(f.sw, SwitchState::Diverging);
    CHECK_FALSE(f.net.isRunThrough(crossings[0].from));
    CHECK_FALSE(f.net.isRunThrough({f.a, End::Finish})); // facing move never is
}

TEST_CASE("turnout branch: Rz 190-1:9 geometry and endOfTrack") {
    const TurnoutType rz = standardTurnout(kGauge1435);
    CHECK(rz.radius == doctest::Approx(190.0));
    const P p0(10, 2, 20), dir(1, 0, 0);
    const CubicCurve b = turnoutBranch(p0, dir, false, rz);
    CHECK(b.length() == doctest::Approx(rz.branchLength()).epsilon(1e-3)); // ~21 m, not a half circle
    const P t = b.tangent(b.length());
    CHECK(std::abs(t.z / t.x) == doctest::Approx(1.0 / 9.0).epsilon(1e-3)); // leaves at 1:9
    CHECK(b.position(0.0).y == doctest::Approx(2.0));
    // endOfTrack + planTrack reproduce the same arc.
    const P end = endOfTrack(p0, dir, 50.0, 300.0, true);
    const CurvePlan plan = planTrack(p0, dir, end);
    REQUIRE(plan.valid);
    CHECK(plan.radius == doctest::Approx(300.0).epsilon(1e-6));
    double len = 0.0;
    for (const auto& c : plan.pieces) len += c.length();
    CHECK(len == doctest::Approx(50.0).epsilon(1e-4));
}

TEST_CASE("supported gauges: only 1435 is playable, other gauges still work in the model") {
    CHECK(isSupportedGauge(kGauge1435));
    CHECK_FALSE(isSupportedGauge(kGauge785));
    CHECK_FALSE(isSupportedGauge(1.0));

    TrackNetwork net;
    net.addSegment(CubicCurve::straight({0, 0, 0}, {100, 0, 0}), kGauge1435);
    CHECK_FALSE(firstUnsupportedGauge(net).has_value());
    const SegmentId narrow = net.addSegment(CubicCurve::straight({0, 0, 50}, {100, 0, 50}), 1.0);
    const auto bad = firstUnsupportedGauge(net);
    REQUIRE(bad.has_value());
    CHECK(*bad == doctest::Approx(1.0));

    const auto r = net.advance({narrow, 10.0, 1}, 30.0);
    CHECK_FALSE(r.blocked);
    CHECK(r.position.s == doctest::Approx(40.0));
    CHECK(standardTurnout(1.0).radius > 0.0);
}

#include "te/core/binary_io.hpp"
#include "te/rail/track_io.hpp"
#include "te/rail/track_profile.hpp"

TEST_CASE("cant: ramp, split keeps it, format v3 round trip, v2 files still load") {
    TrackNetwork net;
    const SegmentId a = net.addSegment(CubicCurve::arcXZ({0, 0, 0}, 300.0, 0.0, 0.3), kGauge1435);
    net.setSegmentCant(a, 0.0, 0.12);
    const double len = net.segment(a).curve.length();
    CHECK(cantAt(net.segment(a), len * 0.5) == doctest::Approx(0.06));
    CHECK(rollAt(net.segment(a), len) == doctest::Approx(std::asin(0.12 / kGauge1435)));

    const auto split = net.splitSegment(a, len * 0.25);
    CHECK(net.segment(split.first).cantEnd == doctest::Approx(0.03));
    CHECK(net.segment(split.second).cantStart == doctest::Approx(0.03));
    CHECK(net.segment(split.second).cantEnd == doctest::Approx(0.12));

    const auto bytes = serializeTrack(net);
    const auto back = deserializeTrack(bytes);
    REQUIRE(back.ok());
    CHECK(back.value().segment(split.second).cantEnd == doctest::Approx(0.12));

    te::ByteWriter w;
    w.write(static_cast<te::u32>(2));
    w.write(static_cast<te::u32>(1));
    for (const P& p : {P{0, 0, 0}, P{10, 0, 0}, P{20, 0, 0}, P{30, 0, 0}}) {
        w.write(p.x);
        w.write(p.y);
        w.write(p.z);
    }
    w.write(kGauge1435);
    w.write(static_cast<te::u32>(0));
    const auto old = deserializeTrack(w.take());
    REQUIRE(old.ok());
    CHECK(old.value().segment(0).cantStart == 0.0);
}

TEST_CASE("profile: grade in per mille and speed limits from cant") {
    const CubicCurve up = CubicCurve::straight({0, 0, 0}, {1000, 20, 0});
    CHECK(gradePermille(up, 500.0) == doctest::Approx(20.0).epsilon(0.01));
    CHECK(maxCurveSpeed(0.0, 0.0) > 1e6);
    CHECK(maxCurveSpeed(300.0, 0.10) > maxCurveSpeed(300.0, 0.0));
    CHECK(maxCurveSpeed(300.0, 0.10) * 3.6 == doctest::Approx(3.6 * std::sqrt(9.81 * 300.0 * 0.23 / 1.5)));
    CHECK(recommendedCant(300.0, 100.0 / 3.6) > 0.0);
    CHECK(recommendedCant(300.0, 100.0 / 3.6) <= kMaxCant);
}

#include "te/rail/curve_builders.hpp"

TEST_CASE("editor tools: turnout catalog and parallel tracks") {
    const auto cat = turnoutCatalog(kGauge1435);
    REQUIRE(cat.size() >= 3);
    CHECK(cat[0].radius == doctest::Approx(190.0));
    CHECK(cat[2].radius == doctest::Approx(500.0));
    CHECK(cat[2].angle < cat[0].angle); // 1:12 is gentler than 1:9
    CHECK(standardTurnout(kGauge1435).radius == doctest::Approx(cat[0].radius));

    const CubicCurve line = CubicCurve::straight({0, 0, 0}, {100, 0, 0});
    const CubicCurve left = offsetCurve(line, kTrackSpacingStation);
    CHECK(left.position(50.0).z == doctest::Approx(-kTrackSpacingStation)); // left of +x is -z (z south)
    CHECK(left.length() == doctest::Approx(100.0));

    const CubicCurve arc = CubicCurve::arcXZ({0, 0, 0}, 300.0, 0.0, 0.5);
    const CubicCurve par = offsetCurve(arc, kTrackSpacingLine);
    for (const double f : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        const auto q = par.position(par.length() * f); // the arc has radius 300 around the origin
        CHECK(std::abs(std::hypot(q.x, q.z) - 300.0) == doctest::Approx(kTrackSpacingLine).epsilon(0.02));
    }
}

TEST_CASE("fragments: a copied curve is rotated about the anchor and moved") {
    const CubicCurve line = CubicCurve::straight({10, 0, 0}, {110, 0, 0});
    const CubicCurve moved = transformedCurve(line, {10, 0, 0}, {10, 0, 50}, 0.0);
    CHECK(moved.position(0.0).z == doctest::Approx(50.0));
    CHECK(moved.length() == doctest::Approx(100.0));
    const CubicCurve turned = transformedCurve(line, {10, 0, 0}, {10, 0, 0}, std::numbers::pi / 2);
    CHECK(turned.position(0.0).x == doctest::Approx(10.0));
    CHECK(std::abs(turned.position(100.0).x - 10.0) < 1e-6);
    CHECK(std::abs(turned.position(100.0).z) == doctest::Approx(100.0));
}

TEST_CASE("track numbers and buffer stops: split, run, connect, format v4") {
    TrackNetwork net;
    const SegmentId a = net.addSegment(CubicCurve::straight({0, 0, 0}, {100, 0, 0}), kGauge1435);
    const SegmentId b = net.addSegment(CubicCurve::straight({100, 0, 0}, {200, 0, 0}), kGauge1435);
    net.connect({a, End::Finish}, {b, End::Start});
    net.setSegmentNumber(a, 3);
    net.setBufferStop({b, End::Finish}, true);
    net.setBufferStop({a, End::Finish}, true); // connected end: refused
    CHECK_FALSE(net.segment(a).bufferStop[1]);
    CHECK(net.segment(b).bufferStop[1]);

    const auto split = net.splitSegment(b, 40.0);
    CHECK_FALSE(net.segment(split.first).bufferStop[1]);
    CHECK(net.segment(split.second).bufferStop[1]);
    const auto run = net.trackRun(split.second);
    REQUIRE(run.size() == 3);
    CHECK(run.front() == a);
    CHECK(run.back() == split.second);

    const auto back = deserializeTrack(serializeTrack(net));
    REQUIRE(back.ok());
    CHECK(back.value().segment(a).number == 3);
    CHECK(back.value().segment(split.second).bufferStop[1]);

    const SegmentId c = net.addSegment(CubicCurve::straight({200, 0, 0}, {250, 0, 0}), kGauge1435);
    net.connect({split.second, End::Finish}, {c, End::Start});
    CHECK_FALSE(net.segment(split.second).bufferStop[1]);
}

#include "te/rail/station_layout.hpp"

TEST_CASE("station layout: fouling point, useful length, crossover and ladder geometry") {
    const TurnoutType rz = turnoutCatalog(kGauge1435)[0];
    TrackNetwork net;
    const SegmentId a = net.addSegment(CubicCurve::straight({0, 0, 0}, {300, 0, 0}), kGauge1435);
    const glm::dvec3 p(100, 0, 0);
    const NodeId sw = net.insertSwitch(a, 100.0, false, turnoutBranch(p, {1, 0, 0}, true, rz));
    const auto fp = foulingPoint(net, sw);
    REQUIRE(fp);
    CHECK(std::hypot(fp->straight.x - fp->diverging.x, fp->straight.z - fp->diverging.z) ==
          doctest::Approx(3.5).epsilon(0.01));
    CHECK(fp->distance > 35.0);
    CHECK(fp->distance < 50.0);
    const SegmentId straightPart = net.node(sw).ends[1].segment;
    const auto lengths = trackLengths(net, net.trackRun(straightPart));
    CHECK(lengths.total == doctest::Approx(200.0));
    CHECK(lengths.useful == doctest::Approx(200.0 - fp->distance));

    const auto x = planCrossover(p, {1, 0, 0}, kTrackSpacingStation, rz);
    REQUIRE(x.valid);
    CHECK(x.secondPoints.z == doctest::Approx(-kTrackSpacingStation));
    REQUIRE(x.middle);
    const glm::dvec3 e1 = x.first.position(x.first.length());
    CHECK(glm::length(x.middle->position(0.0) - e1) < 1e-6);
    CHECK(glm::dot(x.middle->tangent(0.0), x.first.tangent(x.first.length())) > 0.99999);
    CHECK(glm::dot(x.middle->tangent(x.middle->length()), -x.second.tangent(x.second.length())) > 0.99999);
    CHECK_FALSE(planCrossover(p, {1, 0, 0}, 2.0, rz).valid);

    const auto ladder = planLadder(p, {1, 0, 0}, false, 3, kTrackSpacingStation, 100.0, rz);
    REQUIRE(ladder.valid);
    REQUIRE(ladder.tracks.size() == 3);
    CHECK(ladder.switchAt.size() == 2);
    for (int k = 0; k < 3; ++k) {
        CHECK(ladder.tracks[static_cast<size_t>(k)].position(0.0).z == doctest::Approx(kTrackSpacingStation * (k + 1)).epsilon(1e-6));
        CHECK(std::abs(ladder.tracks[static_cast<size_t>(k)].tangent(0.0).z) < 1e-9);
    }
    const glm::dvec3 b0 = ladder.branches[0].tangent(ladder.branches[0].length());
    CHECK(std::abs(b0.z) < 1e-6);
}
