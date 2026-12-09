#include "track_editor.hpp"

#include "demo_track.hpp"

#include <imgui.h>

#include <cmath>
#include <format>
#include <numbers>

namespace game {
namespace {
using te::render::rgba;
constexpr double kSnapRadius = 4.0;  // free-end snapping [m]
constexpr double kHoverRadius = 5.0; // picking a track [m]
constexpr double kLift = 0.35;       // overlay lines above the rails [m]

void drawCurve(te::render::Renderer& r, const te::rail::CubicCurve& c, te::u32 color, double lift = kLift) {
    const double len = c.length();
    const int n = c.isStraight() ? 1 : std::max(2, static_cast<int>(len / 2.0));
    glm::dvec3 prev = c.position(0.0);
    for (int i = 1; i <= n; ++i) {
        const glm::dvec3 cur = c.position(len * i / n);
        r.debugLine(prev + glm::dvec3(0, lift, 0), cur + glm::dvec3(0, lift, 0), color);
        prev = cur;
    }
}

void drawCross(te::render::Renderer& r, const glm::dvec3& p, double size, te::u32 color) {
    const glm::dvec3 up(0, kLift, 0);
    r.debugLine(p + up + glm::dvec3(-size, 0, -size), p + up + glm::dvec3(size, 0, size), color);
    r.debugLine(p + up + glm::dvec3(-size, 0, size), p + up + glm::dvec3(size, 0, -size), color);
    r.debugLine(p, p + glm::dvec3(0, 3.0, 0), color);
}

te::u32 planColor(const te::rail::CurvePlan& plan) {
    if (!plan.valid) return rgba(255, 60, 50);
    if (plan.radius > 0.0 && plan.radius < te::rail::kWarnRadius) return rgba(255, 160, 40);
    return rgba(80, 255, 90);
}
} // namespace

std::optional<te::rail::EndRef> TrackEditor::freeEndNear(const te::rail::TrackNetwork& track,
                                                         const glm::dvec3& p) const {
    std::optional<te::rail::EndRef> best;
    double bestD = kSnapRadius;
    for (const te::rail::EndRef& e : track.freeEnds()) {
        const glm::dvec3 ep = track.endPosition(e);
        if (m_chain && glm::length(ep - m_chainPoint) < 0.05) continue; // the chain's own start
        const double d = std::hypot(ep.x - p.x, ep.z - p.z);
        if (d < bestD) {
            bestD = d;
            best = e;
        }
    }
    return best;
}

std::optional<Command> TrackEditor::update(const EditorInput& in, const te::rail::TrackNetwork& track) {
    m_hasPlan = false;
    m_snapPoint.reset();
    m_hover.reset();
    m_branch.reset();
    m_status.clear();
    if (!in.hasCursor) return std::nullopt;
    switch (m_tool) {
    case EditorTool::Lay: return updateLay(in, track);
    case EditorTool::Switch: return updateSwitch(in, track);
    case EditorTool::Delete: return updateDelete(in, track);
    }
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateLay(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    const std::optional<EndRef> end = freeEndNear(track, in.cursor);
    if (end) m_snapPoint = track.endPosition(*end);

    if (!m_chain) {
        m_status = end ? "click: continue from this track end" : "click: start a new track here";
        if (in.click) {
            m_chain = true;
            m_chainSnapped = end.has_value();
            glm::dvec3 start(in.cursor.x, kTrackHeight, in.cursor.z);
            if (m_precise) start = glm::dvec3(std::round(start.x), kTrackHeight, std::round(start.z));
            m_chainPoint = end ? track.endPosition(*end) : start;
            m_chainDir = end ? outwardDirection(track.segment(end->segment), end->end) : glm::dvec3(0.0);
        }
        return std::nullopt;
    }

    glm::dvec3 target = in.cursor;
    if (end) {
        target = track.endPosition(*end);
        const glm::dvec3 d0 = m_chainSnapped ? m_chainDir : glm::normalize(target - m_chainPoint);
        m_plan = planConnection(m_chainPoint, d0, target, -outwardDirection(track.segment(end->segment), end->end));
    } else {
        if (in.straight && m_chainSnapped) {
            target = m_chainPoint + m_chainDir * std::max(glm::dot(in.cursor - m_chainPoint, m_chainDir), 1.0);
        }
        if (m_precise) target = snapPrecise(target);
        m_plan = planTrack(m_chainPoint, m_chainSnapped ? m_chainDir : glm::dvec3(0.0), target);
    }
    m_hasPlan = true;
    double length = 0.0;
    for (const CubicCurve& c : m_plan.pieces) length += c.length();
    m_status = std::format("length {:.1f} m   radius {}{}{}", length,
                           m_plan.radius > 0.0 ? std::format("{:.0f} m", m_plan.radius) : std::string("straight"),
                           m_plan.valid ? "" : "   INVALID: ", m_plan.valid ? "" : m_plan.problem);
    if (!in.click || !m_plan.valid) return std::nullopt;
    return commitTarget(target, end.has_value(), m_plan);
}

std::optional<Command> TrackEditor::commitTarget(const glm::dvec3& target, bool snapTo,
                                                 const te::rail::CurvePlan& plan) {
    LayTrackCommand cmd{m_chainPoint, target, m_chainSnapped, snapTo, m_gauge};
    if (snapTo) {
        m_chain = false; // connected: chain finished
    } else {
        const te::rail::CubicCurve& last = plan.pieces.back();
        m_chainPoint = last.position(last.length());
        m_chainDir = last.tangent(last.length());
        m_chainSnapped = true;
    }
    return cmd;
}

glm::dvec3 TrackEditor::snapPrecise(const glm::dvec3& cursor) const {
    using namespace te::rail;
    if (!m_chainSnapped) {
        // Free straight: 1 m length steps, heading in 0.5 degree steps.
        const glm::dvec3 v = cursor - m_chainPoint;
        const double len = std::max(1.0, std::round(std::hypot(v.x, v.z)));
        const double step = std::numbers::pi / 360.0;
        const double h = std::round(std::atan2(v.z, v.x) / step) * step;
        return m_chainPoint + glm::dvec3(std::cos(h), 0.0, std::sin(h)) * len;
    }
    // Tangent continuation: round radius to 5 m (above 2 km: straight) and length to 1 m.
    const CurvePlan raw = planTrack(m_chainPoint, m_chainDir, cursor);
    if (raw.pieces.empty()) return cursor;
    double len = 0.0;
    for (const CubicCurve& c : raw.pieces) len += c.length();
    len = std::max(1.0, std::round(len));
    double radius = raw.radius > 0.0 ? std::round(raw.radius / 5.0) * 5.0 : 0.0;
    if (radius > 2000.0) radius = 0.0;
    const glm::dvec3 left(m_chainDir.z, 0.0, -m_chainDir.x);
    const bool isLeft = glm::dot(cursor - m_chainPoint, left) > 0.0;
    return endOfTrack(m_chainPoint, m_chainDir, len, radius, isLeft);
}

std::optional<Command> TrackEditor::drawPanel(const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    (void)track;
    std::optional<Command> out;
    int gauge = m_gauge > 1.2 ? 1 : 0;
    ImGui::TextUnformatted("Gauge:");
    ImGui::SameLine();
    ImGui::RadioButton("785 mm", &gauge, 0);
    ImGui::SameLine();
    ImGui::RadioButton("1435 mm", &gauge, 1);
    m_gauge = gauge == 1 ? kGauge1435 : kGauge785;
    ImGui::SameLine();
    ImGui::Checkbox("Precise (G)", &m_precise);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lengths to 1 m, radii to 5 m, headings to 0.5 deg, points to 1 m grid");

    if (m_tool != EditorTool::Lay) return out;
    ImGui::TextUnformatted("Next piece by numbers:");
    ImGui::SetNextItemWidth(90);
    ImGui::InputDouble("length m", &m_numeric.length, 0.0, 0.0, "%.2f");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    ImGui::InputDouble("radius m (0 = straight)", &m_numeric.radius, 0.0, 0.0, "%.1f");
    ImGui::Checkbox("turn left", &m_numeric.left);
    if (!m_chain || !m_chainSnapped) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("heading deg (new track)", &m_numeric.headingDeg, 0.0, 0.0, "%.2f");
    }
    m_numeric.length = std::clamp(m_numeric.length, 1.0, 5000.0);
    m_numeric.radius = std::max(0.0, m_numeric.radius);
    ImGui::BeginDisabled(!m_chain);
    if (ImGui::Button("Add piece")) {
        glm::dvec3 target;
        if (m_chainSnapped) {
            target = endOfTrack(m_chainPoint, m_chainDir, m_numeric.length, m_numeric.radius, m_numeric.left);
        } else {
            const double h = glm::radians(m_numeric.headingDeg);
            target = m_chainPoint + glm::dvec3(std::cos(h), 0.0, std::sin(h)) * m_numeric.length;
        }
        const CurvePlan plan = planTrack(m_chainPoint, m_chainSnapped ? m_chainDir : glm::dvec3(0.0), target);
        if (plan.valid) {
            out = commitTarget(target, false, plan);
        } else {
            m_status = std::string("INVALID: ") + plan.problem;
        }
    }
    ImGui::EndDisabled();
    if (!m_chain) {
        ImGui::SameLine();
        ImGui::TextDisabled("(click a start point or a track end first)");
    } else {
        ImGui::SameLine();
        ImGui::Text("from (%.2f, %.2f)", m_chainPoint.x, m_chainPoint.z);
    }
    return out;
}

std::optional<Command> TrackEditor::updateSwitch(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "hover a track";
        return std::nullopt;
    }
    const CubicCurve& curve = track.segment(m_hover->segment).curve;
    const glm::dvec3 p = curve.position(m_hover->s);
    const glm::dvec3 d = curve.tangent(m_hover->s) * (m_reverse ? -1.0 : 1.0);
    const bool left = glm::dot(in.cursor - p, glm::dvec3(d.z, 0.0, -d.x)) > 0.0;
    const TurnoutType type = standardTurnout(track.segment(m_hover->segment).gauge);
    m_branch = turnoutBranch(p, d, left, type);
    m_branchValid = m_hover->s >= 2.0 && m_hover->s <= curve.length() - 2.0;
    m_status = m_branchValid ? std::format("turnout {} ({:.1f} m branch, {}), R = flip direction", type.name,
                                           type.branchLength(), left ? "left" : "right")
                             : "too close to a segment end";
    if (in.click && m_branchValid) {
        return AddSwitchCommand{p, left, m_reverse};
    }
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateDelete(const EditorInput& in, const te::rail::TrackNetwork& track) {
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "hover a track";
        return std::nullopt;
    }
    m_status = std::format("segment {} ({:.1f} m): click to delete", m_hover->segment,
                           track.segment(m_hover->segment).curve.length());
    if (in.click) {
        return DeleteSegmentCommand{track.segment(m_hover->segment).curve.position(m_hover->s)};
    }
    return std::nullopt;
}

void TrackEditor::drawOverlay(te::render::Renderer& r, const te::rail::TrackNetwork& track) const {
    for (const te::rail::EndRef& e : track.freeEnds()) {
        drawCross(r, track.endPosition(e), 0.8, rgba(240, 240, 255));
    }
    if (m_snapPoint) {
        drawCross(r, *m_snapPoint, 1.6, rgba(255, 230, 40));
    }
    if (m_tool == EditorTool::Lay && m_chain) {
        drawCross(r, m_chainPoint, 1.2, rgba(80, 200, 255));
        if (m_hasPlan) {
            for (const te::rail::CubicCurve& c : m_plan.pieces) drawCurve(r, c, planColor(m_plan));
        }
    }
    if (m_hover && m_hover->segment < track.segments().size()) {
        const te::rail::CubicCurve& c = track.segment(m_hover->segment).curve;
        if (m_tool == EditorTool::Delete) {
            drawCurve(r, c, rgba(255, 60, 50));
        } else {
            r.debugLine(c.position(m_hover->s), c.position(m_hover->s) + glm::dvec3(0, 3.0, 0), rgba(80, 200, 255));
        }
    }
    if (m_branch) {
        drawCurve(r, *m_branch, m_branchValid ? rgba(80, 255, 90) : rgba(255, 60, 50));
    }
}

} // namespace game
