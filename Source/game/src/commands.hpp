#pragma once

#include "te/core/types.hpp"
#include "te/sim/command_queue.hpp"

#include <glm/glm.hpp>

#include <array>
#include <variant>

namespace game {

// Train driving (M3: one player train).
struct SetThrottleCommand {
    te::i8 notch = 0; // 0..notches of the loco
};
struct SetBrakeValveCommand {
    te::u8 position = 1; // te::dyn::ValvePosition
    te::u8 service = 0;  // FV4a service depth 0..100 %
};
struct SetIndependentBrakeCommand {
    te::u8 percent = 0;
};
struct SetReleaserCommand {
    bool held = false; // odluźniacz lokomotywy
};
struct SetCabLightsCommand {
    bool instruments = false;
    bool cab = false;
};
struct SetHornCommand {
    te::u8 tones = 0; // bit 0 low (horn1), bit 1 high (horn2)
};
struct SetSandCommand {
    bool held = false; // piasecznica
};
// Rail condition for everybody: 0 dry, 1 wet, 2 leaves.
struct SetRailConditionCommand {
    te::u8 condition = 0;
};
// Loco of the narrow-gauge player train (0 Lxd2, 1 WLs150); the trains are placed again.
struct SetNarrowLocoCommand {
    te::u8 loco = 0;
};
// Lamps of the driven loco, one bit each (model785.hpp: 0..2 headlamps of end 1 left, right, top; 3..5 end 2;
// 6..8 red end signals of end 1; 9..11 end 2).
struct SetLightsCommand {
    te::u16 mask = 0;
};
inline constexpr te::u16 kLightsOff = 0, kLightsDrive = 0b011u | (0b011u << 9), kLightsAllWhite = 0b111u;
struct SetReverserCommand {
    te::i8 direction = 0; // +1 forward (towards the loco end), 0 neutral, -1 backward
};
// Couple / uncouple the link behind `vehicle` (towards the rear of its train).
struct CouplingCommand {
    te::u32 vehicle = 0;
    bool couple = false;
};
// Brake hoses of the link behind `vehicle`.
struct HoseCommand {
    te::u32 vehicle = 0;
    bool joined = false;
};
// End cock of `vehicle` at its train-front (rear = false) or train-rear side.
struct CockCommand {
    te::u32 vehicle = 0;
    bool rear = false;
    bool open = false;
};
struct HandbrakeCommand {
    te::u32 vehicle = 0;
    bool on = false;
};
// The driver moves to another loco's cab (only at standstill).
struct TakeCabCommand {
    te::u32 vehicle = 0;
};
// Diesel loco switches (battery, fuel pump, oil pump, starter held, stop held) of `vehicle`.
enum class LocoSwitch : te::u8 { Battery, FuelPump, OilPump, Starter, Stop, Vigilance };
struct LocoSwitchCommand {
    te::u32 vehicle = 0;
    LocoSwitch which = LocoSwitch::Battery;
    bool on = false;
};
// A generic cab control of `vehicle` (Model785::cabControls index): switch position, held button, lever.
struct CabControlCommand {
    te::u32 vehicle = 0;
    te::u8 index = 0;
    float value = 0.f;
};
// Engine running at idle at once (skips the start-up sequence).
struct AutostartCommand {
    te::u32 vehicle = 0;
};
// The vigilance (czuwak) button of `vehicle`.
struct VigilanceCommand {
    te::u32 vehicle = 0;
};
struct SetPausedCommand {
    bool paused = false;
};

struct SetSwitchCommand {
    te::u32 node = 0; // te::rail::NodeId
    te::u8 state = 0; // te::rail::SwitchState
};

// --- Track editor. Commands carry positions, not ids, so they resolve against whatever the
// track looks like when they are applied (robust for undo and, later, multiplayer). ---
struct LayTrackCommand {
    glm::dvec3 from{0.0};
    glm::dvec3 to{0.0};
    bool snapFrom = false; // continue tangent from the free end at `from`
    bool snapTo = false;   // connect to the free end at `to`
    double gauge = 1.435;  // for a new track; a continuation keeps the gauge of the end it starts from
};
// Turnout geometry travels in the command (prefabs come from mods and may differ between machines).
struct TurnoutGeometry {
    double radius = 190.0; // diverging arc [m]
    double angle = 0.0;    // crossing angle [rad]
};
struct AddSwitchCommand {
    glm::dvec3 point{0.0}; // on the track
    bool left = false;     // diverging side, relative to the points' facing direction
    bool reverse = false;  // points face decreasing s
    TurnoutGeometry turnout;
};
// Crossover to the parallel track `spacing` metres to the left/right: turnout, straight, turnout.
struct CrossoverCommand {
    glm::dvec3 point{0.0};
    bool left = false;
    bool reverse = false;
    double spacing = 4.75;
    TurnoutGeometry turnout;
};
// Turnout ladder: `count` new parallel tracks of `length` at `spacing`, fed from a turnout at `point`.
struct LadderCommand {
    glm::dvec3 point{0.0};
    bool left = false;
    bool reverse = false;
    te::u8 count = 3;
    double spacing = 4.75;
    double length = 200.0;
    TurnoutGeometry turnout;
};
// Station track number of the whole track (between switches / ends) under `point`; 0 clears.
struct SetTrackNumberCommand {
    glm::dvec3 point{0.0};
    te::u16 number = 0;
};
// Number of the switch whose points are nearest to `point`.
struct SetSwitchNumberCommand {
    glm::dvec3 point{0.0};
    te::u16 number = 0;
};
// Buffer stop at the free track end nearest to `point`.
struct BufferStopCommand {
    glm::dvec3 point{0.0};
    bool on = true;
};
// Node handle: every segment end at `from` (a node or a free end) moves to `to`, tangents kept.
struct MoveEndCommand {
    glm::dvec3 from{0.0};
    glm::dvec3 to{0.0};
    double angleDeg = 0.0; // the node's direction turns by this (+ = clockwise seen from above)
};
// New length / radius of the segment under `point`, rebuilt from its connected end (the other end must be free).
struct ReshapeSegmentCommand {
    glm::dvec3 point{0.0};
    double length = 50.0;
    double radius = 0.0; // 0 = straight
    bool left = true;    // turning left looking from the start of the segment to its end
};
// A new track `offset` metres to the left (+) or right (-) of the segment under `point`.
struct ParallelTrackCommand {
    glm::dvec3 point{0.0};
    double offset = 4.75;
};
struct DeleteSegmentCommand {
    glm::dvec3 point{0.0};
};
// Vertical profile / cant of the segment under `point`: the end of the segment rises by
// gradePermille over its length (the next tracks are shifted to stay joined); cant [mm] at both ends.
struct SetProfileCommand {
    glm::dvec3 point{0.0};
    bool setGrade = false;
    double gradePermille = 0.0;
    bool setCant = false;
    double cantStartMm = 0.0;
    double cantEndMm = 0.0;
};
// Buildings, roads and loose trees of the map: the one under (x, z) is moved by (dx, dz) and turned about
// its centre, or deleted.
struct MoveObjectCommand {
    double x = 0, z = 0, dx = 0, dz = 0, angleDeg = 0;
};
struct DeleteObjectCommand {
    double x = 0, z = 0;
};
// One brush stroke on the ground (te::world::paintStroke): material 1..4, 0 erases.
inline constexpr int kPaintStrokePoints = 32;
struct PaintStrokeCommand {
    std::array<std::array<float, 2>, kPaintStrokePoints> points{};
    te::u32 count = 0;
    float radius = 2.f;
    te::u8 material = 1;
};
// Platforms.
struct AddPlatformCommand {
    double x0 = 0, z0 = 0, x1 = 0, z1 = 0, width = 4.0, height = 0.76;
};
struct MovePlatformCommand {
    double x = 0, z = 0;   // a point on the platform
    double dx = 0, dz = 0; // translation
};
struct DeletePlatformCommand {
    double x = 0, z = 0;
};
// Copies (or moves) the segments under `picks` (with the joints and switches between them): rotated by
// `angleDeg` about `from` and shifted so that `from` lands on `to`.
inline constexpr int kMaxPasteSegments = 64; // commands stay trivially copyable (network)
struct PasteTrackCommand {
    std::array<glm::dvec3, kMaxPasteSegments> picks{};
    te::u32 count = 0;
    glm::dvec3 from{0.0};
    glm::dvec3 to{0.0};
    double angleDeg = 0.0;
    bool move = false;
};
// Scenery props (pack/<pack>/prop/<model>); the model name travels as fixed chars (commands stay trivially copyable).
inline constexpr std::size_t kPropNameChars = 32;
struct AddPropCommand {
    std::array<char, kPropNameChars> model{};
    double x = 0, z = 0;
    double yaw = 0; // radians
};
struct DeletePropCommand {
    double x = 0, z = 0; // nearest prop within 1.5 m
};
inline constexpr std::size_t kZoneMaxPoints = 48;
struct AddVegetationZoneCommand {
    double density = 10.0; // trees per hectare, 0 = clearing
    te::u32 count = 0;
    std::array<std::array<double, 2>, kZoneMaxPoints> points{}; // x z
};
struct DeleteVegetationZoneCommand {
    double x = 0, z = 0; // the last zone containing the point
};
struct SetZoneDensityCommand {
    double x = 0, z = 0; // the last zone containing the point
    double density = 10.0;
};
struct AddFenceCommand {
    int kind = 0; // te::world::Fence kinds
    te::u32 count = 0;
    std::array<std::array<double, 2>, kZoneMaxPoints> points{}; // x z, a polyline
};
struct DeleteFenceCommand {
    double x = 0, z = 0; // nearest fence within 2 m
};
struct EditUndoCommand {};
struct EditRedoCommand {};

using Command = std::variant<SetThrottleCommand, SetBrakeValveCommand, SetIndependentBrakeCommand, SetReleaserCommand, SetHornCommand, SetCabLightsCommand, SetSandCommand, SetLightsCommand, SetRailConditionCommand, SetNarrowLocoCommand, CouplingCommand, HoseCommand, CockCommand, HandbrakeCommand, TakeCabCommand, LocoSwitchCommand, CabControlCommand, AutostartCommand, VigilanceCommand, SetReverserCommand, SetPausedCommand, SetSwitchCommand, LayTrackCommand,
                             AddSwitchCommand, DeleteSegmentCommand, SetProfileCommand, ParallelTrackCommand, PasteTrackCommand, AddPlatformCommand, MovePlatformCommand, DeletePlatformCommand, AddPropCommand, DeletePropCommand, AddVegetationZoneCommand, DeleteVegetationZoneCommand, SetZoneDensityCommand, AddFenceCommand, DeleteFenceCommand, MoveObjectCommand, DeleteObjectCommand, PaintStrokeCommand, EditUndoCommand, EditRedoCommand,
                             CrossoverCommand, LadderCommand, SetTrackNumberCommand, SetSwitchNumberCommand, BufferStopCommand, MoveEndCommand, ReshapeSegmentCommand>;
using CommandQueue = te::sim::CommandQueue<Command>;

// Input actions (bindings live in app.cpp; later loaded from settings).
enum class Action : te::u16 {
    ThrottleUp,
    ThrottleDown,
    BrakeMore,
    BrakeLess,
    IndependentMore,
    IndependentLess,
    Releaser,
    Sand,
    Horn,
    HornHigh,
    ToggleLights,
    BrakeRunning,
    EmergencyBrake,
    ReverserForward,
    ReverserBackward,
    TogglePause,
    ToggleVsync,
    ToggleDebugPanel,
    Quit,
    MoveForward,
    MoveBack,
    MoveLeft,
    MoveRight,
    MoveUp,
    MoveDown,
    MoveFast,
    ToggleSwitchAhead,
    ToggleFollowCamera,
    ToggleMinimap,
    ToggleTrackLabels,
    ToggleEditor,
};

} // namespace game
