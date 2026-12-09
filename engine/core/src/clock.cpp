#include "te/core/clock.hpp"

#include "te/core/assert.hpp"

#include <chrono>

namespace te {

f64 nowSeconds() noexcept {
    using Clock = std::chrono::steady_clock; // QueryPerformanceCounter on MSVC
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<f64>(Clock::now() - start).count();
}

FixedStepClock::FixedStepClock(u32 ticksPerSecond, u32 maxTicksPerFrame) noexcept
    : m_ticksPerSecond(ticksPerSecond), m_maxTicksPerFrame(maxTicksPerFrame),
      m_tickSeconds(1.0 / static_cast<f64>(ticksPerSecond)) {
    TE_ASSERT(ticksPerSecond > 0 && maxTicksPerFrame > 0);
}

u32 FixedStepClock::advance(f64 frameSeconds) noexcept {
    if (frameSeconds < 0.0) {
        frameSeconds = 0.0;
    }
    m_accumulator += frameSeconds;

    // Integer tick count first; the epsilon absorbs floating point error so that
    // e.g. exactly 1/60 s yields exactly one tick.
    constexpr f64 kEpsilon = 1e-9;
    auto ticks = static_cast<u32>((m_accumulator + kEpsilon) / m_tickSeconds);

    if (ticks > m_maxTicksPerFrame) {
        const f64 excess = static_cast<f64>(ticks - m_maxTicksPerFrame) * m_tickSeconds;
        m_droppedSeconds += excess;
        m_accumulator -= excess;
        ticks = m_maxTicksPerFrame;
    }

    m_accumulator -= static_cast<f64>(ticks) * m_tickSeconds;
    if (m_accumulator < 0.0) {
        m_accumulator = 0.0;
    }
    return ticks;
}

} // namespace te
