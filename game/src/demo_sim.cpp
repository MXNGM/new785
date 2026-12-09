#include "demo_sim.hpp"

#include "te/core/profiler.hpp"

#include <algorithm>
#include <cmath>

namespace game {

void DemoSim::tick(double dt, CommandQueue& commands) {
    TE_PROFILE_ZONE();
    ++m_tick;
    m_previous = m_state;

    commands.consume(m_tick, [this](const CommandQueue::Entry& e) {
        std::visit(
            [this](const auto& cmd) {
                using T = std::decay_t<decltype(cmd)>;
                if constexpr (std::is_same_v<T, SetThrottleCommand>) {
                    m_state.notch = std::clamp<te::i8>(cmd.notch, -5, 5);
                } else if constexpr (std::is_same_v<T, SetPausedCommand>) {
                    m_state.paused = cmd.paused;
                }
            },
            e.command);
    });

    if (m_state.paused) {
        return;
    }
    // Toy dynamics: notch -> acceleration, plus linear drag.
    const double accel = 0.3 * m_state.notch - 0.02 * m_state.v;
    m_state.v = std::clamp(m_state.v + accel * dt, -40.0, 40.0);
    m_state.s = std::fmod(m_state.s + m_state.v * dt + kLoopLength, kLoopLength);
}

double DemoSim::interpolatedS(double alpha) const noexcept {
    double ds = m_state.s - m_previous.s;
    if (ds > kLoopLength * 0.5) ds -= kLoopLength;
    if (ds < -kLoopLength * 0.5) ds += kLoopLength;
    return std::fmod(m_previous.s + ds * alpha + kLoopLength, kLoopLength);
}

} // namespace game
