#pragma once

#include "te/core/types.hpp"
#include "te/sim/command_queue.hpp"

#include <variant>

namespace game {

// M0 demo commands. Real ones (throttle, brake, switch...) come in M3.
struct SetThrottleCommand {
    te::i8 notch = 0; // -5..+5
};
struct SetPausedCommand {
    bool paused = false;
};

using Command = std::variant<SetThrottleCommand, SetPausedCommand>;
using CommandQueue = te::sim::CommandQueue<Command>;

// Input actions (bindings live in app.cpp; later loaded from settings).
enum class Action : te::u16 { ThrottleUp, ThrottleDown, TogglePause, ToggleVsync, ToggleDebugPanel, Quit };

} // namespace game
