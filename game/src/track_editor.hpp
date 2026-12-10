#pragma once

// In-game track editor (client side). Turns mouse/keyboard input into editor commands and
// draws previews; it never modifies the track itself, so every edit goes through the command
// queue (undo/redo and, later, multiplayer editing).

#include "commands.hpp"

#include "te/rail/curve_builders.hpp"
#include "te/rail/track_network.hpp"
#include "te/render/renderer.hpp"
#include "te/world/connector.hpp"
#include "te/world/mods.hpp"
#include "te/world/platform.hpp"
#include "te/world/scenery.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace game {

enum class EditorTool : te::u8 { Lay, Switch, Delete, Profile, Platform, Parallel, Select, Numbers, Handles, Props, Zones, Fences, Ruler, Objects, Connectors, Paint };

struct EditorInput {
    bool hasCursor = false; // cursor ray hits the ground and is not over the UI
    glm::dvec3 cursor{0.0}; // ground point at top-of-rail height
    bool click = false;
    bool held = false; // left button down (and the press started off the UI)
    bool straight = false; // Shift: extend straight
    int rotate = 0;        // , and . : -1 / +1 step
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
    void cancelChain() noexcept {
        m_chain = false;
        m_platHasA = false;
        m_platPicked = false;
        m_selPasting = false;
        m_handlePicked = false;
        m_zonePoints.clear();
        m_fencePoints.clear();
        m_rulerPoints.clear();
        m_objPicked = false;
        m_connEnds.clear();
        m_stroke.clear();
    }
    void setPlatforms(const std::vector<te::world::PlatformPiece>* platforms) noexcept { m_platforms = platforms; }
    // Prop models found in pack/<pack>/prop (tool 0).
    void setPropModels(std::vector<std::string> models) { m_propModels = std::move(models); }
    // Vegetation zones of the simulation (tool -), for the overlay and hover.
    void setZones(const std::vector<te::world::VegetationZone>* zones) noexcept { m_zones = zones; }
    // Fences of the simulation (tool =), for the overlay.
    void setFences(const std::vector<te::world::Fence>* fences) noexcept { m_fences = fences; }
    // Buildings, roads and loose trees of the simulation (tool '), for picking and the overlay.
    void setObjects(const std::vector<te::world::Road>* roads, const std::vector<te::world::Building>* buildings,
                    const std::vector<te::world::Tree>* trees) noexcept {
        m_roads = roads;
        m_buildings = buildings;
        m_trees = trees;
    }
    // Turnout prefabs from mods (and the player's own list).
    void setTurnouts(const std::vector<te::world::TurnoutPrefab>* turnouts) noexcept { m_turnouts = turnouts; }
    // A custom turnout the player asked to keep (the app appends it to the user mod).
    [[nodiscard]] std::optional<te::world::TurnoutPrefab> takeTurnoutToSave() {
        auto t = std::move(m_saveTurnout);
        m_saveTurnout.reset();
        return t;
    }
    [[nodiscard]] bool chainActive() const noexcept { return m_chain; }
    // A connector the player built from picked track ends (the app validates and keeps it).
    [[nodiscard]] std::optional<te::world::Connector> takeConnectorToAdd() {
        auto c = std::move(m_connToAdd);
        m_connToAdd.reset();
        return c;
    }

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
    std::optional<Command> updateProfile(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updatePlatform(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateParallel(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateSelect(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateNumbers(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateHandles(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateProps(const EditorInput& in);
    std::optional<Command> updateZones(const EditorInput& in);
    std::optional<Command> updateFences(const EditorInput& in);
    void updateRuler(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updateObjects(const EditorInput& in);
    void updateConnectors(const EditorInput& in, const te::rail::TrackNetwork& track);
    std::optional<Command> updatePaint(const EditorInput& in);
    [[nodiscard]] PaintStrokeCommand strokeCommand() const;
    [[nodiscard]] te::world::ObjectPick objectAt(double x, double z) const;
    void drawObject(te::render::Renderer& r, te::world::ObjectPick pick, double dx, double dz, double angleDeg, te::u32 color) const;
    [[nodiscard]] std::string rulerText(const glm::dvec3* cursor) const;
    [[nodiscard]] std::optional<Command> finishFence();
    [[nodiscard]] std::optional<Command> finishZone();
    // Turnout currently chosen (prefab of the gauge or the custom one) and its name.
    [[nodiscard]] TurnoutGeometry currentTurnout(double gauge, std::string* name = nullptr) const;
    [[nodiscard]] std::vector<const te::world::TurnoutPrefab*> prefabsFor(double gauge) const;
    [[nodiscard]] std::vector<te::rail::SegmentId> selectedSegments(const te::rail::TrackNetwork& track) const;
    [[nodiscard]] std::optional<te::rail::EndRef> freeEndNear(const te::rail::TrackNetwork& track,
                                                            const glm::dvec3& p) const;

    [[nodiscard]] glm::dvec3 snapPrecise(const glm::dvec3& cursor) const;
    std::optional<Command> commitTarget(const glm::dvec3& target, bool snapTo, const te::rail::CurvePlan& plan);

    EditorTool m_tool = EditorTool::Lay;
    double m_gauge = te::rail::kGauge1435;
    bool m_precise = true; // round lengths to 1 m, radii to 5 m, points to a 1 m grid
    NumericPiece m_numeric;
    const std::vector<te::world::PlatformPiece>* m_platforms = nullptr;
    std::vector<glm::dvec3> m_selPoints; // a point on every selected segment (ids change with edits)
    bool m_selPasting = false;
    bool m_selMove = false;
    glm::dvec3 m_selAnchor{0.0};
    double m_selAngleDeg = 0.0;
    glm::dvec3 m_selTarget{0.0};
    int m_turnoutType = 0;
    const std::vector<te::world::TurnoutPrefab>* m_turnouts = nullptr;
    bool m_customTurnout = false;
    double m_customRadius = 190.0;
    double m_customRatio = 9.0;
    std::array<char, 48> m_customName{};
    std::optional<te::world::TurnoutPrefab> m_saveTurnout;
    int m_switchMode = 0; // 0 single turnout, 1 crossover, 2 ladder
    int m_ladderCount = 3;
    double m_ladderLength = 200.0;
    std::vector<te::rail::CubicCurve> m_preview;
    bool m_previewValid = false;
    int m_numMode = 0; // 0 track number, 1 switch number, 2 buffer stop
    int m_number = 1;
    bool m_handlePicked = false;
    glm::dvec3 m_handleFrom{0.0};
    double m_handleAngle = 0.0;
    std::optional<glm::dvec3> m_handleHover;
    std::optional<glm::dvec3> m_reshapePoint;
    double m_reshapeLength = 50.0;
    double m_reshapeRadius = 0.0;
    bool m_reshapeLeft = true;
    double m_spacing = te::rail::kTrackSpacingStation;
    std::optional<te::rail::CubicCurve> m_parallel;
    int m_platMode = 0; // 0 place, 1 move, 2 delete
    std::vector<std::string> m_propModels;
    int m_propIndex = 0;
    int m_propMode = 0; // 0 place, 1 delete
    const std::vector<te::world::VegetationZone>* m_zones = nullptr;
    std::vector<glm::dvec3> m_zonePoints; // zone being drawn
    glm::dvec3 m_zoneCursor{0.0};
    bool m_zoneCursorShown = false;
    int m_zoneMode = 0; // 0 draw, 1 set density, 2 delete
    int m_zoneHover = -1;
    float m_zoneDensity = 10.f; // trees per hectare
    const std::vector<te::world::Fence>* m_fences = nullptr;
    std::vector<glm::dvec3> m_fencePoints; // fence being drawn
    int m_fenceMode = 0; // 0 draw, 1 delete
    std::vector<glm::dvec3> m_rulerPoints;
    const std::vector<te::world::Road>* m_roads = nullptr;
    const std::vector<te::world::Building>* m_buildings = nullptr;
    const std::vector<te::world::Tree>* m_trees = nullptr;
    int m_objMode = 0; // 0 move / turn, 1 delete
    std::vector<te::rail::EndRef> m_connEnds;
    int m_paintMaterial = 1; // 0 erase, 1 sand, 2 grass, 3 stone, 4 asphalt
    float m_paintRadius = 2.f;
    std::vector<glm::dvec2> m_stroke;
    std::array<char, 64> m_connName{};
    std::optional<te::world::Connector> m_connToAdd;
    bool m_objPicked = false;
    te::world::ObjectPick m_objHover;
    glm::dvec3 m_objFrom{0.0};
    double m_objAngle = 0.0, m_objDx = 0.0, m_objDz = 0.0;
    int m_fenceKind = 0;
    float m_propYawDeg = 0.f;
    bool m_propRandomYaw = true;
    te::u32 m_propPlaced = 0; // seeds the random yaw (same clicks, same result)
    double m_platWidth = 4.0;
    int m_platHeightIdx = 1;
    bool m_platHasA = false;
    glm::dvec3 m_platA{0.0};
    bool m_platPicked = false;
    glm::dvec3 m_platPick{0.0};
    int m_platHover = -1;
    te::world::PlatformPiece m_platPreview;
    bool m_platPreviewValid = false;
    bool m_platPreviewShown = false;
    double m_gradePermille = 0.0;
    double m_cantStartMm = 0.0, m_cantEndMm = 0.0;
    bool m_applyGrade = true, m_applyCant = false;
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
