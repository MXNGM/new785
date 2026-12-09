#pragma once

// M0 demo simulation: one "vehicle" on a 1 km closed loop, driven by commands.
// Shows the whole chain: input -> action -> command -> fixed tick -> interpolated render.

#include "commands.hpp"

namespace game {

struct DemoState {
    double s = 0.0;  // position on the loop [m]
    double v = 0.0;  // speed [m/s]
    te::i8 notch = 0;
    bool paused = false;
};

class DemoSim {
public:
    static constexpr double kLoopLength = 1000.0;

    void tick(double dt, CommandQueue& commands);

    [[nodiscard]] te::TickIndex currentTick() const noexcept { return m_tick; }
    [[nodiscard]] const DemoState& state() const noexcept { return m_state; }
    [[nodiscard]] const DemoState& previousState() const noexcept { return m_previous; }

    // Position interpolated between the last two ticks (alpha 0..1), wrap-aware.
    [[nodiscard]] double interpolatedS(double alpha) const noexcept;

private:
    te::TickIndex m_tick = 0;
    DemoState m_state;
    DemoState m_previous;
};

} // namespace game
