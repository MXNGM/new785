#include "demo_track.hpp"

#include "te/core/assert.hpp"
#include "te/core/log.hpp"
#include "te/rail/curve_builders.hpp"

#include <numbers>

namespace game {

te::rail::TrackPosition buildDemoTrack(te::rail::TrackNetwork& net) {
    using te::rail::CubicCurve;
    using te::rail::End;
    using P = glm::dvec3;
    constexpr double h = kTrackHeight;
    constexpr double R = 100.0;
    constexpr double pi = std::numbers::pi;
    const P north(0, 0, 1);

    net.clear();
    // East straight (x = 100, northbound) with the passing loop at x = 104.
    const auto a = net.addSegment(CubicCurve::straight({R, h, -150}, {R, h, -90}), te::rail::kGauge1435);
    const auto main = net.addSegment(CubicCurve::straight({R, h, -90}, {R, h, 90}), te::rail::kGauge1435);
    const auto outS = net.addSegment(CubicCurve::hermite({R, h, -90}, north, {R + 4, h, -60}, north), te::rail::kGauge1435);
    const auto loop = net.addSegment(CubicCurve::straight({R + 4, h, -60}, {R + 4, h, 60}), te::rail::kGauge1435);
    const auto outN = net.addSegment(CubicCurve::hermite({R + 4, h, 60}, north, {R, h, 90}, north), te::rail::kGauge1435);
    const auto f = net.addSegment(CubicCurve::straight({R, h, 90}, {R, h, 150}), te::rail::kGauge1435);
    // North curve (center z = 150), west straight (southbound), south curve (center z = -150).
    const auto g = net.addSegment(CubicCurve::arcXZ({0, h, 150}, R, 0.0, pi / 2), te::rail::kGauge1435);
    const auto hh = net.addSegment(CubicCurve::arcXZ({0, h, 150}, R, pi / 2, pi), te::rail::kGauge1435);
    const auto west = net.addSegment(CubicCurve::straight({-R, h, 150}, {-R, h, -150}), te::rail::kGauge1435);
    const auto j = net.addSegment(CubicCurve::arcXZ({0, h, -150}, R, pi, 1.5 * pi), te::rail::kGauge1435);
    const auto k = net.addSegment(CubicCurve::arcXZ({0, h, -150}, R, 1.5 * pi, 2.0 * pi), te::rail::kGauge1435);

    // Cant ramps through the four 90-degree curves (peak 80 mm at the middle of each turn).
    net.setSegmentCant(g, 0.0, 0.08);
    net.setSegmentCant(hh, 0.08, 0.0);
    net.setSegmentCant(j, 0.0, 0.08);
    net.setSegmentCant(k, 0.08, 0.0);

    net.addSwitch({a, End::Finish}, {main, End::Start}, {outS, End::Start});
    net.addSwitch({f, End::Start}, {main, End::Finish}, {outN, End::Finish});
    net.connect({outS, End::Finish}, {loop, End::Start});
    net.connect({loop, End::Finish}, {outN, End::Start});
    net.connect({f, End::Finish}, {g, End::Start});
    net.connect({g, End::Finish}, {hh, End::Start});
    net.connect({hh, End::Finish}, {west, End::Start});
    net.connect({west, End::Finish}, {j, End::Start});
    net.connect({j, End::Finish}, {k, End::Start});
    net.connect({k, End::Finish}, {a, End::Start});

    for (const std::string& e : net.validate()) {
        TE_LOG_ERROR("track", "{}", e);
    }
    TE_LOG_INFO("track", "Demo track: {} segments, {} nodes, {:.0f} m", net.segments().size(), net.nodes().size(),
                net.totalLength());
    // West straight runs from z = +150 to -150 (southbound); face north = -1.
    return {west, net.segment(west).curve.length() * 0.5, -1};
}

} // namespace game
