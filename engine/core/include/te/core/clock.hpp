#pragma once

// Time sources.
// - nowSeconds(): monotonic wall-clock time for frame timing and measurements.
//   The SIMULATION must never read it: simulation time is the tick index only.
// - FixedStepClock: turns variable frame time into a number of fixed simulation
//   ticks, plus an interpolation factor for rendering between the last two states.

#include "te/core/types.hpp"

namespace te {

[[nodiscard]] f64 nowSeconds() noexcept;

class Stopwatch {
public:
    Stopwatch() noexcept : m_start(nowSeconds()) {}
    void restart() noexcept { m_start = nowSeconds(); }
    [[nodiscard]] f64 elapsedSeconds() const noexcept { return nowSeconds() - m_start; }
    [[nodiscard]] f64 elapsedMs() const noexcept { return elapsedSeconds() * 1000.0; }

private:
    f64 m_start;
};

class FixedStepClock {
public:
    // maxTicksPerFrame guards against the "spiral of death": if the machine cannot
    // keep up, extra time is dropped (the simulation slows down) instead of
    // trying to catch up forever.
    explicit FixedStepClock(u32 ticksPerSecond, u32 maxTicksPerFrame = 8) noexcept;

    // Feed the real time of the last frame; returns how many ticks to simulate now.
    [[nodiscard]] u32 advance(f64 frameSeconds) noexcept;

    // 0..1: how far real time is between the previous and the current tick.
    [[nodiscard]] f64 alpha() const noexcept { return m_accumulator / m_tickSeconds; }
    [[nodiscard]] f64 tickSeconds() const noexcept { return m_tickSeconds; }
    [[nodiscard]] u32 ticksPerSecond() const noexcept { return m_ticksPerSecond; }
    [[nodiscard]] f64 droppedSeconds() const noexcept { return m_droppedSeconds; }

private:
    u32 m_ticksPerSecond;
    u32 m_maxTicksPerFrame;
    f64 m_tickSeconds;
    f64 m_accumulator = 0.0;
    f64 m_droppedSeconds = 0.0;
};

} // namespace te
