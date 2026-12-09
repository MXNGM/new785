#include "te/world/connector.hpp"

#include <cmath>
#include <format>

namespace te::world {

namespace {

constexpr double kTolerance = 0.05;
constexpr double kStraightTolerance = 0.01;

double distanceToLine(const glm::dvec3& p, const glm::dvec3& a, const glm::dvec3& dir) {
    const glm::dvec3 d = p - a;
    return glm::length(d - dir * glm::dot(d, dir));
}

} // namespace

std::string validateConnector(const rail::TrackNetwork& net, const Connector& c) {
    if (c.tracks != 1 && c.tracks != 2) return std::format("connector '{}': {} tracks (1 or 2)", c.name, c.tracks);
    std::array<glm::dvec3, 2> outer{};
    std::array<glm::dvec3, 2> inner{};
    std::array<glm::dvec3, 2> dir{};
    for (int t = 0; t < c.tracks; ++t) {
        const rail::EndRef e = c.ends[static_cast<usize>(t)];
        if (e.segment >= net.segments().size()) return std::format("connector '{}': no segment {}", c.name, e.segment);
        const rail::TrackSegment& seg = net.segment(e.segment);
        if (seg.nodes[static_cast<usize>(e.end)] != rail::kInvalidId) {
            return std::format("connector '{}': end of segment {} is connected", c.name, e.segment);
        }
        const double length = seg.curve.length();
        if (std::abs(length - kConnectorLength) > kTolerance) {
            return std::format("connector '{}': segment {} is {:.2f} m long, not {:.0f} m", c.name, e.segment, length, kConnectorLength);
        }
        const auto& p = seg.curve.controlPoints();
        const glm::dvec3 axis = glm::normalize(p[3] - p[0]);
        if (distanceToLine(p[1], p[0], axis) > kStraightTolerance || distanceToLine(p[2], p[0], axis) > kStraightTolerance ||
            glm::dot(p[1] - p[0], axis) < 0.0 || glm::dot(p[3] - p[2], axis) < 0.0) {
            return std::format("connector '{}': segment {} is not straight", c.name, e.segment);
        }
        const bool atFinish = e.end == rail::End::Finish;
        outer[static_cast<usize>(t)] = atFinish ? p[3] : p[0];
        inner[static_cast<usize>(t)] = atFinish ? p[0] : p[3];
        dir[static_cast<usize>(t)] = atFinish ? axis : -axis;
    }
    if (c.tracks == 1) return {};
    if (c.ends[0].segment == c.ends[1].segment) return std::format("connector '{}': both tracks on one segment", c.name);
    const glm::dvec3 right = glm::normalize(glm::dvec3(-dir[0].z, 0.0, dir[0].x));
    for (const glm::dvec3& p : {outer[1], inner[1]}) {
        const double d = distanceToLine(p, outer[0], dir[0]);
        if (std::abs(d - kConnectorSpacing) > kTolerance) {
            return std::format("connector '{}': track spacing {:.2f} m, not {:.1f} m", c.name, d, kConnectorSpacing);
        }
    }
    if (glm::dot(dir[0], dir[1]) < 0.0) return std::format("connector '{}': outer ends on opposite sides", c.name);
    if (std::abs(glm::dot(outer[1] - outer[0], dir[0])) > kTolerance) {
        return std::format("connector '{}': outer ends not aligned", c.name);
    }
    if (glm::dot(outer[1] - outer[0], right) < 0.0) return std::format("connector '{}': tracks not left to right", c.name);
    return {};
}

} // namespace te::world
