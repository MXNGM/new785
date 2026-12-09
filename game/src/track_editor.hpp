#pragma once

// In-game track editor (client side). Turns mouse/keyboard input into editor commands and
// draws previews; it never modifies the track itself, so every edit goes through the command
// queue (undo/redo and, later, multiplayer editing).

#include "commands.hpp"

#include "te/rail/curve_builders.hpp"
#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"

#include <optional>
#include <string>

namespace game {

enum class EditorTool : te::u8 { Lay, Switch, Delete };

struct EditorInput {
    bool hasCursor = false; // cursor ray hits the ground and is not over the UI
    glm::dvec3 cursor{0.0}; // ground point at top-of-rail height
    bool click = false;
    bool straight = false; // Shift: extend straight
};

// Numeric input of the next piece (the "professional" way: exact lengths and radii).
struct NumericPiece {
    double length = 50.0;
    double radius = 0.0; // 0 = straight
    bool left = true;
    double headingDeg = 0.0; // only for a new (free) start: 0 = +X (east), 90 = +Z (south)
};

class TrackEditor {
public:
    void setTool(EditorTool tool) {
        m_tool = tool;
        cancelChain();
    }
    [[nodiscard]] EditorTool tool() const noexcept { return m_tool; }
    void toggleReverse() noexcept { m_reverse = !m_reverse; }
    [[nodiscard]] bool reverse() const noexcept { return m_reverse; }
    void cancelChain() noexcept { m_chain = false; }
    [[nodiscard]] bool chainActive() const noexcept { return m_chain; }

    // Updates hover/preview; returns a command when the user committed an edit.
    std::optional<Command> update(const EditorInput& in, const te::rail::TrackNetwork& track);
    void drawOverlay(te::render::Renderer& renderer, const te::rail::TrackNetwork& track) const;
    // One-line description of the current preview (radius, problem) for the panel.
    [[nodiscard]] const std::string& status() const noexcept { return m_status; }

    // Editor options panel (gauge, precision, numeric entry). Returns a command if one was issued.
    std::optional<Command> drawPanel(const te::rail::TrackNetwork& track);
    void togglePrecise() noexcept { m_precise = !m_precise; }

private:
    std::optional<Command> updateLay(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateSwitch(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateDelete(const EditorInput& in, const te::rail::TrackNetwork& track);
    [[nodiscard]] std::optional<te::rail::EndRef> freeEndNear(const te::rail::TrackNetwork& track,
                                                            const glm::dvec3& p) const;

    [[nodiscard]] glm::dvec3 snapPrecise(const glm::dvec3& cursor) const;
    std::optional<Command> commitTarget(const glm::dvec3& target, bool snapTo, const te::rail::CurvePlan& plan);

    EditorTool m_tool = EditorTool::Lay;
    double m_gauge = te::rail::kGauge1435;
    bool m_precise = true; // round lengths to 1 m, radii to 5 m, points to a 1 m grid
    NumericPiece m_numeric;
    bool m_reverse = false;
    // Lay chain: where the next piece starts.
    bool m_chain = false;
    bool m_chainSnapped = false; // start is a (soon) free end: continue tangent
    glm::dvec3 m_chainPoint{0.0};
    glm::dvec3 m_chainDir{0.0};
    // Preview state (rebuilt every update).
    te::rail::CurvePlan m_plan;
    bool m_hasPlan = false;
    std::optional<glm::dvec3> m_snapPoint;
    std::optional<te::rail::NearestResult> m_hover;
    std::optional<te::rail::CubicCurve> m_branch;
    bool m_branchValid = false;
    std::string m_status;
};

} // namespace game
