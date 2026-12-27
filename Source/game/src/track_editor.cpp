#include "track_editor.hpp"

#include "demo_track.hpp"

#include "te/rail/station_layout.hpp"
#include "te/rail/track_profile.hpp"

#include <imgui.h>

#include <algorithm>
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
    m_parallel.reset();
    m_platHover = -1;
    m_platPreviewShown = false;
    m_preview.clear();
    m_previewValid = false;
    m_handleHover.reset();
    m_status.clear();
    if (!in.hasCursor) return std::nullopt;
    switch (m_tool) {
    case EditorTool::Lay: return updateLay(in, track);
    case EditorTool::Switch: return updateSwitch(in, track);
    case EditorTool::Delete: return updateDelete(in, track);
    case EditorTool::Profile: return updateProfile(in, track);
    case EditorTool::Platform: return updatePlatform(in, track);
    case EditorTool::Parallel: return updateParallel(in, track);
    case EditorTool::Select: return updateSelect(in, track);
    case EditorTool::Numbers: return updateNumbers(in, track);
    case EditorTool::Handles: return updateHandles(in, track);
    case EditorTool::Props: return updateProps(in);
    case EditorTool::Zones: return updateZones(in);
    case EditorTool::Fences: return updateFences(in);
    case EditorTool::Ruler: updateRuler(in, track); return std::nullopt;
    case EditorTool::Objects: return updateObjects(in);
    case EditorTool::Connectors: updateConnectors(in, track); return std::nullopt;
    case EditorTool::Paint: return updatePaint(in);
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
    ImGui::TextUnformatted("Gauge: 1435 mm");
    m_gauge = kGauge1435;
    ImGui::SameLine();
    ImGui::Checkbox("Precise (G)", &m_precise);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lengths to 1 m, radii to 5 m, headings to 0.5 deg, points to 1 m grid");

    if (m_tool == EditorTool::Select) {
        ImGui::Text("selected: %zu", m_selPoints.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("clear")) {
            m_selPoints.clear();
            m_selPasting = false;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(m_selPoints.empty());
        if (ImGui::SmallButton("copy")) {
            m_selPasting = true;
            m_selMove = false;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("move")) {
            m_selPasting = true;
            m_selMove = true;
        }
        ImGui::EndDisabled();
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("rotation deg", &m_selAngleDeg, 0.0, 0.0, "%.1f");
        ImGui::SameLine();
        if (ImGui::SmallButton("+15")) m_selAngleDeg += 15.0;
        ImGui::SameLine();
        if (ImGui::SmallButton("-15")) m_selAngleDeg -= 15.0;
        return out;
    }
    if (m_tool == EditorTool::Switch) {
        ImGui::RadioButton("turnout", &m_switchMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("crossover (turnout, 1:n, turnout)", &m_switchMode, 1);
        ImGui::SameLine();
        ImGui::RadioButton("ladder", &m_switchMode, 2);
        const auto list = prefabsFor(kGauge1435);
        ImGui::TextUnformatted("Turnouts (mods/tracks):");
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            ImGui::SameLine();
            if (ImGui::RadioButton(list[static_cast<std::size_t>(i)]->name.c_str(), !m_customTurnout && m_turnoutType == i)) {
                m_turnoutType = i;
                m_customTurnout = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("custom", m_customTurnout)) m_customTurnout = true;
        if (m_customTurnout) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("R m", &m_customRadius, 0.0, 0.0, "%.0f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("1:n", &m_customRatio, 0.0, 0.0, "%.1f");
            m_customRadius = std::clamp(m_customRadius, 60.0, 3000.0);
            m_customRatio = std::clamp(m_customRatio, 4.5, 30.0);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(140);
            ImGui::InputTextWithHint("##tname", "name", m_customName.data(), m_customName.size());
            ImGui::SameLine();
            if (ImGui::SmallButton("save to my list")) {
                te::world::TurnoutPrefab t;
                t.name = m_customName[0] ? std::string(m_customName.data())
                                         : std::format("R {:.0f} 1:{:.1f}", m_customRadius, m_customRatio);
                t.gauge = kGauge1435;
                t.radius = m_customRadius;
                t.ratio = m_customRatio;
                m_saveTurnout = t;
            }
            ImGui::TextDisabled("branch %.1f m, angle %.2f deg (saved to mods/tracks/user.txt)",
                                m_customRadius * std::atan(1.0 / m_customRatio),
                                glm::degrees(std::atan(1.0 / m_customRatio)));
        }
        if (m_switchMode != 0) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("track spacing m", &m_spacing, 0.0, 0.0, "%.2f");
            m_spacing = std::clamp(m_spacing, 3.5, 30.0);
        }
        if (m_switchMode == 2) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            ImGui::InputInt("tracks", &m_ladderCount);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("length m", &m_ladderLength, 0.0, 0.0, "%.0f");
            m_ladderCount = std::clamp(m_ladderCount, 1, 16);
            m_ladderLength = std::clamp(m_ladderLength, 10.0, 2000.0);
        }
        return out;
    }
    if (m_tool == EditorTool::Paint) {
        static constexpr const char* kMaterials[] = {"erase", "sand", "grass", "stone", "asphalt", "farmland", "concrete", "earth"};
        for (int i = 0; i <= te::world::kPaintMaterials; ++i) {
            if (i > 0) ImGui::SameLine();
            ImGui::RadioButton(kMaterials[i], &m_paintMaterial, i);
        }
        ImGui::SetNextItemWidth(200);
        ImGui::SliderFloat("radius m##paint", &m_paintRadius, 0.5f, static_cast<float>(te::world::kPaintMaxRadius), "%.1f",
                           ImGuiSliderFlags_Logarithmic);
        ImGui::TextDisabled("1 m cells; everything except grass keeps grass and trees away");
        return out;
    }
    if (m_tool == EditorTool::Connectors) {
        ImGui::Text("picked track ends: %zu", m_connEnds.size());
        ImGui::SetNextItemWidth(220);
        ImGui::InputText("direction##conn", m_connName.data(), m_connName.size());
        const std::string name(m_connName.data());
        ImGui::BeginDisabled(m_connEnds.empty() || name.empty());
        if (ImGui::SmallButton("add connector")) {
            te::world::Connector c;
            c.name = name;
            c.tracks = static_cast<int>(m_connEnds.size());
            c.ends[0] = m_connEnds[0];
            if (m_connEnds.size() == 2) {
                c.ends[1] = m_connEnds[1];
                const glm::dvec3 d = te::rail::outwardDirection(track.segment(c.ends[0].segment), c.ends[0].end);
                const glm::dvec3 left(d.z, 0.0, -d.x);
                if (glm::dot(track.endPosition(c.ends[1]) - track.endPosition(c.ends[0]), left) > 0.0) std::swap(c.ends[0], c.ends[1]);
            }
            m_connToAdd = c;
            m_connEnds.clear();
        }
        ImGui::EndDisabled();
        return out;
    }
    if (m_tool == EditorTool::Objects) {
        ImGui::RadioButton("move / turn##obj", &m_objMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("delete##obj", &m_objMode, 1);
        if (m_objPicked) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("turn deg##obj", &m_objAngle, 0.0, 0.0, "%.1f");
            m_objAngle = std::clamp(m_objAngle, -180.0, 180.0);
        }
        ImGui::TextDisabled("map buildings, roads and single trees; forest zones: tool -");
        return out;
    }
    if (m_tool == EditorTool::Ruler) {
        ImGui::TextDisabled("heading: 0 = +X (east), 90 = +Z (south); snaps to track ends");
        if (m_rulerPoints.size() >= 2) ImGui::TextUnformatted(rulerText(nullptr).c_str());
        if (!m_rulerPoints.empty() && ImGui::SmallButton("clear##ruler")) m_rulerPoints.clear();
        return out;
    }
    if (m_tool == EditorTool::Fences) {
        ImGui::RadioButton("draw##fence", &m_fenceMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("delete##fence", &m_fenceMode, 1);
        static constexpr const char* kKinds[] = {"metal mesh", "concrete slabs", "brick", "wood", "hedge"};
        static_assert(std::size(kKinds) == te::world::kFenceKinds);
        ImGui::SetNextItemWidth(160);
        ImGui::Combo("kind##fence", &m_fenceKind, kKinds, te::world::kFenceKinds);
        if (m_fenceMode == 0 && m_fencePoints.size() >= 2) {
            if (ImGui::Button("Finish fence (Enter)")) out = finishFence();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) && m_fenceMode == 0 && !out) out = finishFence();
        return out;
    }
    if (m_tool == EditorTool::Zones) {
        ImGui::RadioButton("draw##zone", &m_zoneMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("set density##zone", &m_zoneMode, 1);
        ImGui::SameLine();
        ImGui::RadioButton("delete##zone", &m_zoneMode, 2);
        ImGui::SetNextItemWidth(200);
        ImGui::SliderFloat("trees per ha", &m_zoneDensity, 0.f, static_cast<float>(te::world::kMaxVegetationDensity), "%.0f",
                           ImGuiSliderFlags_Logarithmic);
        static constexpr std::pair<const char*, float> kPresets[] = {{"clearing", 0.f}, {"rare", 8.f}, {"sparse", 30.f},
                                                                    {"park", 80.f}, {"forest", 250.f}};
        for (const auto& [label, value] : kPresets) {
            ImGui::SameLine();
            if (ImGui::SmallButton(label)) m_zoneDensity = value;
        }
        if (m_zoneMode == 0 && m_zonePoints.size() >= 3) {
            if (ImGui::Button("Close zone (Enter)")) out = finishZone();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) && m_zoneMode == 0 && !out) out = finishZone();
        return out;
    }
    if (m_tool == EditorTool::Props) {
        ImGui::RadioButton("place##prop", &m_propMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("delete##prop", &m_propMode, 1);
        if (!m_propModels.empty()) {
            m_propIndex = std::clamp(m_propIndex, 0, static_cast<int>(m_propModels.size()) - 1);
            ImGui::SetNextItemWidth(160);
            if (ImGui::BeginCombo("model##prop", m_propModels[static_cast<std::size_t>(m_propIndex)].c_str())) {
                for (std::size_t i = 0; i < m_propModels.size(); ++i) {
                    if (ImGui::Selectable(m_propModels[i].c_str(), static_cast<int>(i) == m_propIndex)) m_propIndex = static_cast<int>(i);
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::Checkbox("random turn", &m_propRandomYaw);
            if (!m_propRandomYaw) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120);
                ImGui::SliderFloat("turn deg", &m_propYawDeg, 0.f, 360.f, "%.0f");
            }
        }
        return out;
    }
    if (m_tool == EditorTool::Numbers) {
        ImGui::RadioButton("track number", &m_numMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("switch number", &m_numMode, 1);
        ImGui::SameLine();
        ImGui::RadioButton("buffer stop", &m_numMode, 2);
        if (m_numMode != 2) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputInt("number (0 clears)", &m_number);
            m_number = std::clamp(m_number, 0, 9999);
        }
        return out;
    }
    if (m_tool == EditorTool::Handles) {
        ImGui::TextUnformatted("Click a node or track end to move it; click a track to edit it:");
        if (m_handlePicked) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("turn deg##h", &m_handleAngle, 0.0, 0.0, "%.1f");
            m_handleAngle = std::clamp(m_handleAngle, -90.0, 90.0);
            ImGui::SameLine();
            if (ImGui::SmallButton("turn in place (Enter)") || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
                m_handlePicked = false;
                return MoveEndCommand{m_handleFrom, m_handleFrom, m_handleAngle};
            }
        }
        if (m_reshapePoint) {
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("length m##rs", &m_reshapeLength, 0.0, 0.0, "%.1f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            ImGui::InputDouble("radius m (0 = straight)##rs", &m_reshapeRadius, 0.0, 0.0, "%.0f");
            ImGui::SameLine();
            ImGui::Checkbox("turn left##rs", &m_reshapeLeft);
            ImGui::SameLine();
            if (ImGui::SmallButton("apply")) {
                out = ReshapeSegmentCommand{*m_reshapePoint, std::max(1.0, m_reshapeLength), std::max(0.0, m_reshapeRadius),
                                            m_reshapeLeft};
                m_reshapePoint.reset();
            }
            ImGui::TextDisabled("one end must be free: the track is rebuilt from its connected end");
        }
        return out;
    }
    if (m_tool == EditorTool::Parallel) {
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("spacing m", &m_spacing, 0.0, 0.0, "%.2f");
        ImGui::SameLine();
        if (ImGui::SmallButton("4.75 station")) m_spacing = kTrackSpacingStation;
        ImGui::SameLine();
        if (ImGui::SmallButton("4.50 line")) m_spacing = kTrackSpacingLine;
        m_spacing = std::clamp(m_spacing, 2.5, 30.0);
        return out;
    }
    if (m_tool == EditorTool::Platform) {
        ImGui::RadioButton("place", &m_platMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("move", &m_platMode, 1);
        ImGui::SameLine();
        ImGui::RadioButton("delete", &m_platMode, 2);
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("width m", &m_platWidth, 0.0, 0.0, "%.1f");
        m_platWidth = std::clamp(m_platWidth, 1.0, 12.0);
        ImGui::TextUnformatted("height above rail head:");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            ImGui::RadioButton(std::format("{:.2f} m", te::world::kPlatformHeights[i]).c_str(), &m_platHeightIdx, i);
        }
        return out;
    }
    if (m_tool == EditorTool::Profile) {
        ImGui::Checkbox("grade", &m_applyGrade);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("per mille (+ climbs towards the end of the segment)", &m_gradePermille, 0.0, 0.0, "%.1f");
        ImGui::Checkbox("cant", &m_applyCant);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("start mm", &m_cantStartMm, 0.0, 0.0, "%.0f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputDouble("end mm (+ raises the right rail)", &m_cantEndMm, 0.0, 0.0, "%.0f");
        m_gradePermille = std::clamp(m_gradePermille, -60.0, 60.0);
        m_cantStartMm = std::clamp(m_cantStartMm, -160.0, 160.0);
        m_cantEndMm = std::clamp(m_cantEndMm, -160.0, 160.0);
        return out;
    }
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

std::vector<const te::world::TurnoutPrefab*> TrackEditor::prefabsFor(double gauge) const {
    std::vector<const te::world::TurnoutPrefab*> out;
    if (!m_turnouts) return out;
    for (const te::world::TurnoutPrefab& t : *m_turnouts) {
        if (std::abs(t.gauge - gauge) < 1e-6) out.push_back(&t);
    }
    return out;
}

TurnoutGeometry TrackEditor::currentTurnout(double gauge, std::string* name) const {
    if (m_customTurnout) {
        if (name) *name = std::format("custom R {:.0f} 1:{:.1f}", m_customRadius, m_customRatio);
        return {m_customRadius, std::atan(1.0 / m_customRatio)};
    }
    const auto list = prefabsFor(gauge);
    if (!list.empty()) {
        const auto& t = *list[static_cast<std::size_t>(std::clamp(m_turnoutType, 0, static_cast<int>(list.size()) - 1))];
        if (name) *name = t.name;
        return {t.radius, std::atan(1.0 / t.ratio)};
    }
    const te::rail::TurnoutType t = te::rail::standardTurnout(gauge);
    if (name) *name = t.name;
    return {t.radius, t.angle};
}

std::optional<Command> TrackEditor::updateSwitch(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    m_hover = track.nearest(in.cursor, m_switchMode == 0 ? kHoverRadius : kHoverRadius * 3.0);
    if (!m_hover) {
        m_status = m_switchMode == 0 ? "hover a track" : "hover a track, the cursor side picks left or right";
        return std::nullopt;
    }
    const TrackSegment& seg = track.segment(m_hover->segment);
    const CubicCurve& curve = seg.curve;
    const glm::dvec3 p = curve.position(m_hover->s);
    const glm::dvec3 d = curve.tangent(m_hover->s) * (m_reverse ? -1.0 : 1.0);
    const bool left = glm::dot(in.cursor - p, glm::dvec3(d.z, 0.0, -d.x)) > 0.0;
    std::string name;
    const TurnoutGeometry geo = currentTurnout(seg.gauge, &name);
    const TurnoutType type{name.c_str(), geo.radius, geo.angle};
    const bool farFromEnds = m_hover->s >= 2.0 && m_hover->s <= curve.length() - 2.0;
    if (m_switchMode == 1) {
        const CrossoverPlan plan = planCrossover(p, d, left ? m_spacing : -m_spacing, type);
        auto other = plan.valid ? track.nearest(plan.secondPoints, 0.3) : std::nullopt;
        bool onCurve = false;
        if (plan.valid && (!other || other->segment == m_hover->segment)) {
            const double along = glm::dot(plan.secondPoints - p, d);
            const double sB = std::clamp(m_hover->s + (m_reverse ? -along : along), 0.0, curve.length());
            const glm::dvec3 tA = curve.tangent(sB) * (m_reverse ? -1.0 : 1.0);
            other = track.nearest(curve.position(sB) + glm::dvec3(tA.z, 0.0, -tA.x) * (left ? m_spacing : -m_spacing), 0.5);
            onCurve = true;
        }
        m_previewValid = plan.valid && farFromEnds && other && other->segment != m_hover->segment;
        if (plan.valid) {
            m_preview = {plan.first, plan.second};
            if (plan.middle) m_preview.push_back(*plan.middle);
        }
        m_status = m_previewValid ? std::format("crossover {} to the track {:.2f} m {}{}, R = flip direction", name, m_spacing,
                                                left ? "left" : "right", onCurve ? " (on a curve: middle fitted on click)" : "")
                                  : (!plan.valid ? std::string(plan.problem) : std::string("no parallel track there"));
        if (in.click && m_previewValid) return CrossoverCommand{p, left, m_reverse, m_spacing, geo};
        return std::nullopt;
    }
    if (m_switchMode == 2) {
        const LadderPlan plan = planLadder(p, d, left, m_ladderCount, m_spacing, m_ladderLength, type);
        m_previewValid = plan.valid && farFromEnds;
        if (plan.valid) {
            m_preview = {plan.first, plan.diagonal, plan.lastCurve};
            m_preview.insert(m_preview.end(), plan.branches.begin(), plan.branches.end());
            m_preview.insert(m_preview.end(), plan.tracks.begin(), plan.tracks.end());
        }
        m_status = m_previewValid ? std::format("ladder {}: {} tracks {:.0f} m at {:.2f} m, {}", name, m_ladderCount,
                                                m_ladderLength, m_spacing, left ? "left" : "right")
                                  : (!plan.valid ? std::string(plan.problem) : std::string("too close to a segment end"));
        if (in.click && m_previewValid) {
            return LadderCommand{p, left, m_reverse, static_cast<te::u8>(m_ladderCount), m_spacing, m_ladderLength, geo};
        }
        return std::nullopt;
    }
    m_branch = turnoutBranch(p, d, left, type);
    m_branchValid = farFromEnds;
    m_status = m_branchValid ? std::format("turnout {} ({:.1f} m branch, {}), R = flip direction", name,
                                           type.branchLength(), left ? "left" : "right")
                             : "too close to a segment end";
    if (in.click && m_branchValid) return AddSwitchCommand{p, left, m_reverse, geo};
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateNumbers(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    if (m_numMode == 2) {
        std::optional<EndRef> best;
        double bestD = kSnapRadius;
        for (const EndRef& e : track.freeEnds()) {
            const glm::dvec3 q = track.endPosition(e);
            const double dist = std::hypot(q.x - in.cursor.x, q.z - in.cursor.z);
            if (dist < bestD) {
                bestD = dist;
                best = e;
            }
        }
        if (!best) {
            m_status = "hover a free track end";
            return std::nullopt;
        }
        const bool on = !track.segment(best->segment).bufferStop[static_cast<std::size_t>(best->end)];
        m_snapPoint = track.endPosition(*best);
        m_status = on ? "click: put a buffer stop here" : "click: remove the buffer stop";
        if (in.click) return BufferStopCommand{*m_snapPoint, on};
        return std::nullopt;
    }
    if (m_numMode == 1) {
        std::optional<NodeId> best;
        double bestD = kSnapRadius;
        for (NodeId i = 0; i < track.nodes().size(); ++i) {
            if (track.node(i).kind != NodeKind::Switch) continue;
            const glm::dvec3 q = track.endPosition(track.node(i).ends[0]);
            const double dist = std::hypot(q.x - in.cursor.x, q.z - in.cursor.z);
            if (dist < bestD) {
                bestD = dist;
                best = i;
            }
        }
        if (!best) {
            m_status = "hover the points of a switch";
            return std::nullopt;
        }
        m_snapPoint = track.endPosition(track.node(*best).ends[0]);
        m_status = std::format("switch {}: click to renumber it to {}", track.node(*best).number, m_number);
        if (in.click) return SetSwitchNumberCommand{*m_snapPoint, static_cast<te::u16>(m_number)};
        return std::nullopt;
    }
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "hover a track";
        return std::nullopt;
    }
    const auto run = track.trackRun(m_hover->segment);
    for (const SegmentId id : run) m_preview.push_back(track.segment(id).curve);
    m_previewValid = true;
    const TrackLengths len = trackLengths(track, run);
    const te::u16 current = track.segment(m_hover->segment).number;
    m_status = std::format("track {}: {:.0f} m, useful {:.0f} m; click to number it {}",
                           current ? std::to_string(current) : std::string("(none)"), len.total, len.useful, m_number);
    if (in.click) {
        return SetTrackNumberCommand{track.segment(m_hover->segment).curve.position(m_hover->s), static_cast<te::u16>(m_number)};
    }
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateHandles(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    const glm::dvec3 cur = m_precise ? glm::dvec3(std::round(in.cursor.x * 10.0) / 10.0, in.cursor.y,
                                                  std::round(in.cursor.z * 10.0) / 10.0)
                                     : in.cursor;
    if (m_handlePicked) {
        m_handleAngle = std::clamp(m_handleAngle + in.rotate * (in.straight ? 0.1 : 1.0), -90.0, 90.0);
        const glm::dvec3 delta(cur.x - m_handleFrom.x, 0.0, cur.z - m_handleFrom.z);
        for (SegmentId i = 0; i < track.segments().size(); ++i) {
            auto c = track.segment(i).curve.controlPoints();
            bool moved = false;
            for (const End e : {End::Start, End::Finish}) {
                const glm::dvec3 q = track.endPosition({i, e});
                if (std::hypot(q.x - m_handleFrom.x, q.z - m_handleFrom.z) > 0.5) continue;
                const std::size_t a = e == End::Start ? 0 : 3, b = e == End::Start ? 1 : 2;
                c[a] += delta;
                c[b] = c[a] + rotateFlat(c[b] + delta - c[a], m_handleAngle);
                moved = true;
            }
            if (moved) m_preview.push_back(CubicCurve(c[0], c[1], c[2], c[3]));
        }
        m_previewValid = true;
        m_status = std::format("moving by {:.1f} m, turn {:+.1f} deg (, . turn, Shift fine): click to drop (Esc cancels)",
                               glm::length(delta), m_handleAngle);
        if (in.click) {
            m_handlePicked = false;
            return MoveEndCommand{m_handleFrom, glm::dvec3(cur.x, m_handleFrom.y, cur.z), m_handleAngle};
        }
        return std::nullopt;
    }
    std::optional<glm::dvec3> best;
    double bestD = 3.0;
    for (SegmentId i = 0; i < track.segments().size(); ++i) {
        for (const End e : {End::Start, End::Finish}) {
            const glm::dvec3 q = track.endPosition({i, e});
            const double dist = std::hypot(q.x - in.cursor.x, q.z - in.cursor.z);
            if (dist < bestD) {
                bestD = dist;
                best = q;
            }
        }
    }
    if (best) {
        m_handleHover = best;
        m_status = "click: pick up this node / track end";
        if (in.click) {
            m_handlePicked = true;
            m_handleFrom = *best;
            m_handleAngle = 0.0;
        }
        return std::nullopt;
    }
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "hover a node to move it, or a track to change its length / radius";
        return std::nullopt;
    }
    const CubicCurve& c = track.segment(m_hover->segment).curve;
    m_status = std::format("segment {:.1f} m, R {}: click to edit its length / radius", c.length(),
                           c.isStraight() ? std::string("straight") : std::format("{:.0f} m", curveRadiusAt(c, c.length() * 0.5)));
    if (in.click) {
        m_reshapePoint = c.position(m_hover->s);
        m_reshapeLength = std::round(c.length() * 10.0) / 10.0;
        const double r = c.isStraight() ? 0.0 : curveRadiusAt(c, c.length() * 0.5);
        m_reshapeRadius = r > 5000.0 ? 0.0 : std::round(r);
        const glm::dvec3 t0 = c.tangent(0.0), t1 = c.tangent(c.length());
        m_reshapeLeft = t0.z * t1.x - t0.x * t1.z > 0.0;
    }
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateProfile(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "hover a track";
        return std::nullopt;
    }
    const TrackSegment& seg = track.segment(m_hover->segment);
    const double s = m_hover->s;
    const double radius = curveRadiusAt(seg.curve, s);
    m_status = std::format("segment {} ({:.0f} m): grade {:.1f} per mille, cant {:.0f} mm{}", m_hover->segment,
                           seg.curve.length(), gradePermille(seg.curve, s), cantAt(seg, s) * 1000.0,
                           radius > 0.0 ? std::format(", R {:.0f} m, max {:.0f} km/h", radius,
                                                      maxCurveSpeed(radius, std::abs(cantAt(seg, s))) * 3.6)
                                        : "");
    if (in.click && (m_applyGrade || m_applyCant)) {
        SetProfileCommand cmd;
        cmd.point = seg.curve.position(s);
        cmd.setGrade = m_applyGrade;
        cmd.gradePermille = m_gradePermille;
        cmd.setCant = m_applyCant;
        cmd.cantStartMm = m_cantStartMm;
        cmd.cantEndMm = m_cantEndMm;
        return cmd;
    }
    return std::nullopt;
}

std::vector<te::rail::SegmentId> TrackEditor::selectedSegments(const te::rail::TrackNetwork& track) const {
    std::vector<te::rail::SegmentId> ids;
    for (const glm::dvec3& p : m_selPoints) {
        if (const auto hit = track.nearest(p, 0.5)) {
            if (std::find(ids.begin(), ids.end(), hit->segment) == ids.end()) ids.push_back(hit->segment);
        }
    }
    return ids;
}

std::optional<Command> TrackEditor::updateSelect(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    const glm::dvec3 cur = m_precise ? snapPrecise(in.cursor) : in.cursor;
    if (m_selPasting) {
        m_selTarget = cur;
        m_status = std::format("{} {} segments: click to drop (Esc cancels), rotation {:.1f} deg",
                               m_selMove ? "moving" : "copying", m_selPoints.size(), m_selAngleDeg);
        if (!in.click) return std::nullopt;
        PasteTrackCommand cmd;
        cmd.count = static_cast<te::u32>(std::min<std::size_t>(m_selPoints.size(), kMaxPasteSegments));
        for (te::u32 i = 0; i < cmd.count; ++i) cmd.picks[i] = m_selPoints[i];
        cmd.from = m_selAnchor;
        cmd.to = cur;
        cmd.angleDeg = m_selAngleDeg;
        cmd.move = m_selMove;
        m_selPasting = false;
        m_selPoints.clear();
        return cmd;
    }
    m_hover = track.nearest(in.cursor, kHoverRadius);
    if (!m_hover) {
        m_status = "click tracks to select or deselect them";
        return std::nullopt;
    }
    m_status = std::format("segment {}: click to select / deselect ({} selected)", m_hover->segment, m_selPoints.size());
    if (!in.click) return std::nullopt;
    const CubicCurve& c = track.segment(m_hover->segment).curve;
    const glm::dvec3 mid = c.position(c.length() * 0.5);
    for (auto it = m_selPoints.begin(); it != m_selPoints.end(); ++it) {
        const auto hit = track.nearest(*it, 0.5);
        if (hit && hit->segment == m_hover->segment) {
            m_selPoints.erase(it);
            return std::nullopt;
        }
    }
    if (m_selPoints.size() >= static_cast<std::size_t>(kMaxPasteSegments)) {
        m_status = "selection is full (64 segments)";
        return std::nullopt;
    }
    m_selPoints.push_back(mid);
    m_selAnchor = c.position(0.0);
    if (m_selPoints.size() > 1) {
        const auto ids = selectedSegments(track);
        if (!ids.empty()) m_selAnchor = track.segment(ids.front()).curve.position(0.0);
    }
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateParallel(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    m_hover = track.nearest(in.cursor, kHoverRadius * 3.0);
    if (!m_hover) {
        m_status = "hover a track, the cursor side picks left or right";
        return std::nullopt;
    }
    const CubicCurve& curve = track.segment(m_hover->segment).curve;
    const glm::dvec3 p = curve.position(m_hover->s);
    const glm::dvec3 d = curve.tangent(m_hover->s);
    const bool left = glm::dot(in.cursor - p, glm::dvec3(d.z, 0.0, -d.x)) > 0.0;
    const double offset = left ? m_spacing : -m_spacing;
    m_parallel = offsetCurve(curve, offset);
    m_status = std::format("parallel track {:.2f} m to the {}", m_spacing, left ? "left" : "right");
    if (in.click) return ParallelTrackCommand{p, offset};
    return std::nullopt;
}

std::optional<Command> TrackEditor::updateProps(const EditorInput& in) {
    if (m_propModels.empty()) {
        m_status = "no props in pack/<pack>/prop";
        return std::nullopt;
    }
    m_propIndex = std::clamp(m_propIndex, 0, static_cast<int>(m_propModels.size()) - 1);
    if (m_propMode == 1) {
        m_status = "click a prop to delete it";
        if (in.click) return DeletePropCommand{in.cursor.x, in.cursor.z};
        return std::nullopt;
    }
    const std::string& model = m_propModels[static_cast<std::size_t>(m_propIndex)];
    m_status = "click: place " + model;
    if (!in.click) return std::nullopt;
    AddPropCommand cmd;
    std::copy_n(model.data(), std::min(model.size(), cmd.model.size() - 1), cmd.model.data());
    cmd.x = in.cursor.x;
    cmd.z = in.cursor.z;
    double yawDeg = m_propYawDeg;
    if (m_propRandomYaw) {
        te::u32 h = (++m_propPlaced) * 0x9e3779b9u ^ 785u;
        h ^= h >> 15;
        h *= 0x2c1b3c6du;
        h ^= h >> 12;
        yawDeg = static_cast<double>(h % 360u);
    }
    cmd.yaw = yawDeg * 0.017453292519943295;
    return cmd;
}

std::optional<Command> TrackEditor::finishZone() {
    if (m_zonePoints.size() < 3) return std::nullopt;
    AddVegetationZoneCommand cmd;
    cmd.density = static_cast<double>(m_zoneDensity);
    cmd.count = static_cast<te::u32>(std::min(m_zonePoints.size(), kZoneMaxPoints));
    for (te::u32 i = 0; i < cmd.count; ++i) cmd.points[i] = {m_zonePoints[i].x, m_zonePoints[i].z};
    m_zonePoints.clear();
    return cmd;
}

std::optional<Command> TrackEditor::updateZones(const EditorInput& in) {
    m_zoneCursorShown = in.hasCursor;
    m_zoneCursor = in.cursor;
    m_zoneHover = -1;
    if (m_zones && in.hasCursor) {
        for (int i = static_cast<int>(m_zones->size()) - 1; i >= 0 && m_zoneHover < 0; --i) {
            if (te::world::pointInPolygon((*m_zones)[static_cast<std::size_t>(i)].points, in.cursor.x, in.cursor.z)) m_zoneHover = i;
        }
    }
    if (m_zoneMode != 0) {
        m_zonePoints.clear();
        const char* what = m_zoneMode == 1 ? "set its density" : "delete it";
        m_status = m_zoneHover >= 0 ? std::format("zone {:.0f} trees/ha: click to {}", (*m_zones)[static_cast<std::size_t>(m_zoneHover)].density, what)
                                    : "hover a zone";
        if (!in.click || m_zoneHover < 0) return std::nullopt;
        if (m_zoneMode == 1) return SetZoneDensityCommand{in.cursor.x, in.cursor.z, static_cast<double>(m_zoneDensity)};
        return DeleteVegetationZoneCommand{in.cursor.x, in.cursor.z};
    }
    const bool closing = m_zonePoints.size() >= 3 && glm::length(glm::dvec2(in.cursor.x - m_zonePoints[0].x, in.cursor.z - m_zonePoints[0].z)) < 4.0;
    m_status = m_zonePoints.empty() ? "click the zone corners; click the first one (or Enter) to close, Esc cancels"
                                    : std::format("{} points{}", m_zonePoints.size(), closing ? ": click to close the zone" : "");
    if (!in.click) return std::nullopt;
    if (closing) return finishZone();
    m_zonePoints.push_back(in.cursor);
    if (m_zonePoints.size() >= kZoneMaxPoints) return finishZone();
    return std::nullopt;
}

std::optional<Command> TrackEditor::finishFence() {
    if (m_fencePoints.size() < 2) {
        m_fencePoints.clear();
        return std::nullopt;
    }
    AddFenceCommand cmd;
    cmd.kind = m_fenceKind;
    cmd.count = static_cast<te::u32>(std::min(m_fencePoints.size(), kZoneMaxPoints));
    for (te::u32 i = 0; i < cmd.count; ++i) cmd.points[i] = {m_fencePoints[i].x, m_fencePoints[i].z};
    m_fencePoints.clear();
    return cmd;
}

PaintStrokeCommand TrackEditor::strokeCommand() const {
    PaintStrokeCommand cmd;
    cmd.count = static_cast<te::u32>(std::min<std::size_t>(m_stroke.size(), kPaintStrokePoints));
    for (te::u32 i = 0; i < cmd.count; ++i) cmd.points[i] = {static_cast<float>(m_stroke[i].x), static_cast<float>(m_stroke[i].y)};
    cmd.radius = m_paintRadius;
    cmd.material = static_cast<te::u8>(m_paintMaterial);
    return cmd;
}

std::optional<Command> TrackEditor::updatePaint(const EditorInput& in) {
    m_zoneCursorShown = in.hasCursor;
    m_zoneCursor = in.cursor;
    if (in.rotate != 0) m_paintRadius = std::clamp(m_paintRadius * (in.rotate > 0 ? 1.25f : 0.8f), 0.5f, static_cast<float>(te::world::kPaintMaxRadius));
    m_status = std::format("hold LMB to paint, radius {:.1f} m (, . change)", m_paintRadius);
    if (in.held && in.hasCursor) {
        const glm::dvec2 p(in.cursor.x, in.cursor.z);
        if (m_stroke.empty() || glm::length(p - m_stroke.back()) > m_paintRadius * 0.3) m_stroke.push_back(p);
        if (m_stroke.size() >= static_cast<std::size_t>(kPaintStrokePoints)) {
            const PaintStrokeCommand cmd = strokeCommand();
            m_stroke = {m_stroke.back()};
            return cmd;
        }
        return std::nullopt;
    }
    if (m_stroke.empty()) return std::nullopt;
    const PaintStrokeCommand cmd = strokeCommand();
    m_stroke.clear();
    return cmd;
}

void TrackEditor::updateConnectors(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::rail;
    for (const EndRef& e : m_connEnds) {
        if (e.segment >= track.segments().size()) {
            m_connEnds.clear();
            break;
        }
    }
    const std::optional<EndRef> end = in.hasCursor ? freeEndNear(track, in.cursor) : std::nullopt;
    if (end) m_snapPoint = track.endPosition(*end);
    m_status = end ? "click: pick / unpick this track end (1 or 2 ends, 50 m straight each)" : "hover a free track end at the map edge";
    if (!end || !in.click) return;
    const auto it = std::find_if(m_connEnds.begin(), m_connEnds.end(),
                                 [&](const EndRef& e) { return e.segment == end->segment && e.end == end->end; });
    if (it != m_connEnds.end()) m_connEnds.erase(it);
    else if (m_connEnds.size() < 2) m_connEnds.push_back(*end);
}

te::world::ObjectPick TrackEditor::objectAt(double x, double z) const {
    if (!m_roads || !m_buildings || !m_trees) return {};
    return te::world::pickObject(*m_roads, *m_buildings, *m_trees, x, z);
}

std::optional<Command> TrackEditor::updateObjects(const EditorInput& in) {
    using te::world::ObjectKind;
    if (m_objPicked) {
        m_objAngle = std::clamp(m_objAngle + in.rotate * (in.straight ? 1.0 : 15.0), -180.0, 180.0);
        if (in.hasCursor) {
            m_objDx = in.cursor.x - m_objFrom.x;
            m_objDz = in.cursor.z - m_objFrom.z;
            if (m_precise) {
                m_objDx = std::round(m_objDx);
                m_objDz = std::round(m_objDz);
            }
        }
        m_status = std::format("moving by {:.1f} m, turn {:+.0f} deg (, . turn 15, Shift 1): click to drop (Esc cancels)",
                               std::hypot(m_objDx, m_objDz), m_objAngle);
        if (in.click) {
            m_objPicked = false;
            return MoveObjectCommand{m_objFrom.x, m_objFrom.z, m_objDx, m_objDz, m_objAngle};
        }
        return std::nullopt;
    }
    m_objHover = in.hasCursor ? objectAt(in.cursor.x, in.cursor.z) : te::world::ObjectPick{};
    static constexpr const char* kNames[] = {"", "tree", "building", "road"};
    if (m_objHover.kind == ObjectKind::None) {
        m_status = "hover a building, road or tree";
        return std::nullopt;
    }
    m_status = std::format("click: {} this {}", m_objMode == 1 ? "delete" : "pick up", kNames[static_cast<int>(m_objHover.kind)]);
    if (!in.click) return std::nullopt;
    if (m_objMode == 1) return DeleteObjectCommand{in.cursor.x, in.cursor.z};
    m_objPicked = true;
    m_objFrom = in.cursor;
    m_objAngle = m_objDx = m_objDz = 0.0;
    return std::nullopt;
}

void TrackEditor::drawObject(te::render::Renderer& r, te::world::ObjectPick pick, double dx, double dz, double angleDeg,
                             te::u32 color) const {
    using te::world::ObjectKind;
    if (pick.kind == ObjectKind::Tree && m_trees && pick.index < m_trees->size()) {
        const te::world::Tree& t = (*m_trees)[pick.index];
        drawCross(r, {t.x + dx, 0.0, t.z + dz}, 1.5, color);
        return;
    }
    std::vector<te::world::Point2> pts;
    bool closed = false;
    if (pick.kind == ObjectKind::Building && m_buildings && pick.index < m_buildings->size()) {
        pts = (*m_buildings)[pick.index].points;
        closed = true;
    } else if (pick.kind == ObjectKind::Road && m_roads && pick.index < m_roads->size()) {
        pts = (*m_roads)[pick.index].points;
    } else {
        return;
    }
    te::world::transformPoints(pts, dx, dz, angleDeg);
    for (std::size_t k = 0; k + 1 < pts.size() + (closed ? 1 : 0); ++k) {
        const auto& a = pts[k];
        const auto& b = pts[(k + 1) % pts.size()];
        r.debugLine({a.x, 0.6, a.z}, {b.x, 0.6, b.z}, color);
    }
}

void TrackEditor::updateRuler(const EditorInput& in, const te::rail::TrackNetwork& track) {
    m_zoneCursorShown = in.hasCursor;
    glm::dvec3 p(in.cursor.x, kTrackHeight, in.cursor.z);
    if (const auto end = freeEndNear(track, in.cursor)) {
        p = track.endPosition(*end);
    } else if (m_precise) {
        p = glm::dvec3(std::round(p.x), kTrackHeight, std::round(p.z));
    }
    m_zoneCursor = p;
    if (in.click && in.hasCursor) m_rulerPoints.push_back(p);
    m_status = m_rulerPoints.empty() ? std::string("click points to measure (Esc clears)") : rulerText(in.hasCursor ? &p : nullptr);
}

std::string TrackEditor::rulerText(const glm::dvec3* cursor) const {
    std::vector<glm::dvec3> pts = m_rulerPoints;
    if (cursor) pts.push_back(*cursor);
    double total = 0.0;
    std::string text;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::dvec2 d(pts[i + 1].x - pts[i].x, pts[i + 1].z - pts[i].z);
        const double len = glm::length(d);
        total += len;
        double heading = glm::degrees(std::atan2(d.y, d.x));
        if (heading < 0.0) heading += 360.0;
        text += std::format("{}{}: {:.2f} m, heading {:.1f} deg", text.empty() ? "" : "\n", i + 1, len, heading);
        if (i > 0) {
            const glm::dvec2 prev(pts[i].x - pts[i - 1].x, pts[i].z - pts[i - 1].z);
            if (glm::length(prev) > 1e-6 && len > 1e-6) {
                const double turn = glm::degrees(std::atan2(prev.x * d.y - prev.y * d.x, glm::dot(prev, d)));
                text += std::format(", turn {:+.1f} deg (inner {:.1f})", turn, 180.0 - std::abs(turn));
            }
        }
    }
    if (pts.size() > 2) text += std::format("\ntotal {:.2f} m", total);
    return text;
}

std::optional<Command> TrackEditor::updateFences(const EditorInput& in) {
    m_zoneCursorShown = in.hasCursor;
    m_zoneCursor = in.cursor;
    if (m_fenceMode == 1) {
        m_fencePoints.clear();
        m_status = "click a fence to delete it";
        if (in.click) return DeleteFenceCommand{in.cursor.x, in.cursor.z};
        return std::nullopt;
    }
    const bool onLast = !m_fencePoints.empty() &&
                        glm::length(glm::dvec2(in.cursor.x - m_fencePoints.back().x, in.cursor.z - m_fencePoints.back().z)) < 1.0;
    m_status = m_fencePoints.empty() ? "click the fence start, then each next post; click the last point again (or Enter) to finish, Esc cancels"
                                     : std::format("{} points, {:.1f} m to the cursor{}", m_fencePoints.size(),
                                                   glm::length(glm::dvec2(in.cursor.x - m_fencePoints.back().x, in.cursor.z - m_fencePoints.back().z)),
                                                   onLast ? ": click to finish" : "");
    if (!in.click) return std::nullopt;
    if (onLast) return finishFence();
    m_fencePoints.push_back(in.cursor);
    if (m_fencePoints.size() >= kZoneMaxPoints) return finishFence();
    return std::nullopt;
}

std::optional<Command> TrackEditor::updatePlatform(const EditorInput& in, const te::rail::TrackNetwork& track) {
    using namespace te::world;
    const glm::dvec3 cur = m_precise ? snapPrecise(in.cursor) : in.cursor;
    const int hover = m_platforms ? findPlatform(*m_platforms, cur.x, cur.z) : -1;
    if (m_platMode == 0) {
        if (!m_platHasA) {
            m_status = "click the platform start";
            if (in.click) {
                m_platA = cur;
                m_platHasA = true;
            }
            return std::nullopt;
        }
        PlatformPiece p{m_platA.x, m_platA.z, cur.x, cur.z, m_platWidth, kPlatformHeights[m_platHeightIdx]};
        m_platPreview = p;
        m_platPreviewShown = true;
        m_platPreviewValid = p.length() >= kMinPlatformLength && platformClear(track, p);
        m_status = std::format("platform {:.0f} m x {:.1f} m: {}", p.length(), p.width,
                               m_platPreviewValid ? "click to place (Esc cancels)"
                                                  : (p.length() < kMinPlatformLength ? "too short" : "edge closer than 1.75 m to a track"));
        if (in.click && m_platPreviewValid) {
            m_platHasA = false;
            return AddPlatformCommand{p.x0, p.z0, p.x1, p.z1, p.width, p.height};
        }
        return std::nullopt;
    }
    m_platHover = hover;
    if (m_platMode == 2) {
        m_status = hover >= 0 ? "click to delete the platform" : "hover a platform";
        if (in.click && hover >= 0) return DeletePlatformCommand{cur.x, cur.z};
        return std::nullopt;
    }
    if (!m_platPicked) {
        m_status = hover >= 0 ? "click to pick the platform up" : "hover a platform";
        if (in.click && hover >= 0) {
            m_platPick = cur;
            m_platPicked = true;
        }
        return std::nullopt;
    }
    const glm::dvec3 d = cur - m_platPick;
    const int i = findPlatform(*m_platforms, m_platPick.x, m_platPick.z);
    if (i >= 0) {
        PlatformPiece p = (*m_platforms)[static_cast<std::size_t>(i)];
        p.x0 += d.x;
        p.x1 += d.x;
        p.z0 += d.z;
        p.z1 += d.z;
        m_platPreview = p;
        m_platPreviewShown = true;
        m_platPreviewValid = platformClear(track, p);
    }
    m_status = m_platPreviewValid ? "click to drop (Esc cancels)" : "edge closer than 1.75 m to a track";
    if (in.click && m_platPreviewValid) {
        m_platPicked = false;
        return MovePlatformCommand{m_platPick.x, m_platPick.z, d.x, d.z};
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
    auto drawPlatform = [&](const te::world::PlatformPiece& p, te::u32 color) {
        const double len = p.length();
        if (len < 1e-6) return;
        const double ux = (p.x1 - p.x0) / len, uz = (p.z1 - p.z0) / len;
        const double hw = p.width * 0.5;
        const double y = 0.6;
        const glm::dvec3 c[4] = {{p.x0 - uz * hw, y, p.z0 + ux * hw}, {p.x1 - uz * hw, y, p.z1 + ux * hw},
                                 {p.x1 + uz * hw, y, p.z1 - ux * hw}, {p.x0 + uz * hw, y, p.z0 - ux * hw}};
        for (int i = 0; i < 4; ++i) r.debugLine(c[i], c[(i + 1) % 4], color);
    };
    if (m_tool == EditorTool::Select) {
        const auto ids = selectedSegments(track);
        for (const te::rail::SegmentId id : ids) {
            const te::rail::CubicCurve& c = track.segment(id).curve;
            if (m_selPasting) {
                drawCurve(r, te::rail::transformedCurve(c, m_selAnchor, m_selTarget, glm::radians(m_selAngleDeg)),
                          m_selMove ? rgba(255, 230, 40) : rgba(80, 230, 90));
            } else {
                drawCurve(r, c, rgba(80, 200, 255));
            }
        }
        if (m_selPasting) drawCross(r, m_selTarget, 1.2, rgba(255, 230, 40));
    }
    if (m_tool == EditorTool::Paint && m_zoneCursorShown) {
        static constexpr te::u32 kColors[] = {rgba(255, 90, 70), rgba(230, 200, 120), rgba(90, 200, 70), rgba(170, 170, 170), rgba(60, 60, 70),
                                              rgba(120, 85, 50), rgba(190, 188, 182), rgba(130, 100, 70)};
        const te::u32 color = kColors[std::clamp(m_paintMaterial, 0, te::world::kPaintMaterials)];
        constexpr int kSides = 24;
        for (int k = 0; k < kSides; ++k) {
            const double a0 = 6.283185307179586 * k / kSides, a1 = 6.283185307179586 * (k + 1) / kSides;
            r.debugLine(m_zoneCursor + glm::dvec3(std::cos(a0) * m_paintRadius, 0.1, std::sin(a0) * m_paintRadius),
                        m_zoneCursor + glm::dvec3(std::cos(a1) * m_paintRadius, 0.1, std::sin(a1) * m_paintRadius), color);
        }
        for (std::size_t k = 0; k + 1 < m_stroke.size(); ++k)
            r.debugLine({m_stroke[k].x, 0.1, m_stroke[k].y}, {m_stroke[k + 1].x, 0.1, m_stroke[k + 1].y}, color);
    }
    if (m_tool == EditorTool::Connectors) {
        for (const te::rail::EndRef& e : m_connEnds) {
            if (e.segment < track.segments().size()) drawCross(r, track.endPosition(e), 1.5, rgba(255, 230, 40));
        }
    }
    if (m_tool == EditorTool::Objects) {
        if (m_objPicked) {
            const auto pick = objectAt(m_objFrom.x, m_objFrom.z);
            drawObject(r, pick, 0.0, 0.0, 0.0, rgba(160, 160, 160));
            drawObject(r, pick, m_objDx, m_objDz, m_objAngle, rgba(255, 230, 40));
        } else {
            drawObject(r, m_objHover, 0.0, 0.0, 0.0, m_objMode == 1 ? rgba(255, 90, 70) : rgba(80, 200, 255));
        }
    }
    if (m_tool == EditorTool::Ruler) {
        const glm::dvec3 up(0.0, 0.3, 0.0);
        for (std::size_t k = 0; k + 1 < m_rulerPoints.size(); ++k) r.debugLine(m_rulerPoints[k] + up, m_rulerPoints[k + 1] + up, rgba(255, 230, 40));
        for (const glm::dvec3& p : m_rulerPoints) drawCross(r, p, 0.5, rgba(255, 230, 40));
        if (!m_rulerPoints.empty() && m_zoneCursorShown) r.debugLine(m_rulerPoints.back() + up, m_zoneCursor + up, rgba(255, 160, 40));
        if (m_zoneCursorShown) drawCross(r, m_zoneCursor, 0.3, rgba(255, 160, 40));
    }
    if (m_tool == EditorTool::Fences) {
        if (m_fences) {
            for (const te::world::Fence& f : *m_fences) {
                for (std::size_t k = 0; k + 1 < f.points.size(); ++k)
                    r.debugLine({f.points[k].x, 1.2, f.points[k].z}, {f.points[k + 1].x, 1.2, f.points[k + 1].z},
                                m_fenceMode == 1 ? rgba(255, 120, 90) : rgba(200, 200, 210));
            }
        }
        for (std::size_t k = 0; k + 1 < m_fencePoints.size(); ++k) r.debugLine(m_fencePoints[k], m_fencePoints[k + 1], rgba(255, 230, 40));
        for (const glm::dvec3& p : m_fencePoints) drawCross(r, p, 0.5, rgba(255, 230, 40));
        if (!m_fencePoints.empty() && m_zoneCursorShown) r.debugLine(m_fencePoints.back(), m_zoneCursor, rgba(255, 230, 40));
    }
    if (m_tool == EditorTool::Zones) {
        if (m_zones) {
            for (std::size_t i = 0; i < m_zones->size(); ++i) {
                const auto& pts = (*m_zones)[i].points;
                const bool hover = static_cast<int>(i) == m_zoneHover && m_zoneMode != 0;
                const te::u32 color = hover ? (m_zoneMode == 2 ? rgba(255, 60, 50) : rgba(255, 230, 40))
                                            : ((*m_zones)[i].density <= 0.0 ? rgba(200, 160, 90) : rgba(60, 200, 80));
                for (std::size_t k = 0; k < pts.size(); ++k) {
                    const auto& a = pts[k];
                    const auto& b = pts[(k + 1) % pts.size()];
                    r.debugLine({a.x, 0.5, a.z}, {b.x, 0.5, b.z}, color);
                }
            }
        }
        for (std::size_t k = 0; k + 1 < m_zonePoints.size(); ++k) r.debugLine(m_zonePoints[k], m_zonePoints[k + 1], rgba(255, 230, 40));
        if (!m_zonePoints.empty() && m_zoneCursorShown) {
            r.debugLine(m_zonePoints.back(), m_zoneCursor, rgba(255, 230, 40));
            if (m_zonePoints.size() >= 2) r.debugLine(m_zoneCursor, m_zonePoints.front(), rgba(160, 160, 60));
        }
    }
    if (m_tool == EditorTool::Parallel && m_parallel) drawCurve(r, *m_parallel, rgba(80, 230, 90));
    if (m_tool == EditorTool::Platform) {
        if (m_platPreviewShown) drawPlatform(m_platPreview, m_platPreviewValid ? rgba(80, 230, 90) : rgba(255, 60, 50));
        if (m_platHover >= 0 && m_platforms) {
            drawPlatform((*m_platforms)[static_cast<std::size_t>(m_platHover)],
                         m_platMode == 2 ? rgba(255, 60, 50) : rgba(255, 230, 40));
        }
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
    for (const te::rail::CubicCurve& c : m_preview) {
        drawCurve(r, c, m_tool == EditorTool::Numbers ? rgba(80, 200, 255)
                        : (m_previewValid ? rgba(80, 255, 90) : rgba(255, 60, 50)));
    }
    if (m_tool == EditorTool::Handles) {
        for (te::rail::SegmentId i = 0; i < track.segments().size(); ++i) {
            const te::rail::CubicCurve& c = track.segment(i).curve;
            drawCross(r, c.position(0.0), 0.4, rgba(120, 180, 255));
            drawCross(r, c.position(c.length()), 0.4, rgba(120, 180, 255));
        }
        if (m_handleHover) drawCross(r, *m_handleHover, 1.6, rgba(255, 230, 40));
        if (m_handlePicked) drawCross(r, m_handleFrom, 1.2, rgba(255, 120, 40));
        if (m_reshapePoint) {
            if (const auto hit = track.nearest(*m_reshapePoint, 0.5)) drawCurve(r, track.segment(hit->segment).curve, rgba(255, 230, 40));
        }
    }
}

} // namespace game
