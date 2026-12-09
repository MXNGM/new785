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
struct AddSwitchCommand {
    glm::dvec3 point{0.0}; // on the track
    bool left = false;     // diverging side, relative to the points' facing direction
    bool reverse = false;  // points face decreasing s
    te::u8 type = 0;       // index in te::rail::turnoutCatalog(gauge)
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
// Platforms (not covered by undo yet).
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
struct EditUndoCommand {};
struct EditRedoCommand {};

using Command = std::variant<SetThrottleCommand, SetBrakeValveCommand, SetIndependentBrakeCommand, SetReleaserCommand, SetSandCommand, SetRailConditionCommand, SetNarrowLocoCommand, CouplingCommand, HoseCommand, CockCommand, HandbrakeCommand, TakeCabCommand, LocoSwitchCommand, AutostartCommand, VigilanceCommand, SetReverserCommand, SetPausedCommand, SetSwitchCommand, LayTrackCommand,
                             AddSwitchCommand, DeleteSegmentCommand, SetProfileCommand, ParallelTrackCommand, PasteTrackCommand, AddPlatformCommand, MovePlatformCommand, DeletePlatformCommand, EditUndoCommand, EditRedoCommand>;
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
    ToggleEditor,
};

} // namespace game
