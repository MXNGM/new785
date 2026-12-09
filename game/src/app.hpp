#pragma once

#include "commands.hpp"
#include "demo_sim.hpp"

#include "te/core/clock.hpp"
#include "te/debugui/debug_ui.hpp"
#include "te/platform/action_map.hpp"
#include "te/platform/window.hpp"
#include "te/rhi_gl/gl_device.hpp"

#include <array>
#include <memory>

namespace game {

class App {
public:
    // Returns process exit code.
    int run();

private:
    bool init();
    void handleInput();
    void drawDebugPanel(double alpha);
    void updateStats(double frameSeconds, double tickMs, te::u32 ticks);

    std::unique_ptr<te::platform::Window> m_window;
    std::unique_ptr<te::rhi::gl::Device> m_device;
    std::unique_ptr<te::debugui::DebugUi> m_ui;
    te::platform::ActionMap m_actions;

    te::FixedStepClock m_clock{60};
    CommandQueue m_commands;
    DemoSim m_sim;
    bool m_showDebugPanel = true;

    // Stats
    std::array<float, 240> m_frameTimes{};
    te::usize m_frameTimeIndex = 0;
    double m_statAccum = 0.0;
    int m_statFrames = 0;
    int m_statTicks = 0;
    double m_statTickMs = 0.0;
    double m_fps = 0.0;
    double m_tps = 0.0;
    double m_avgTickMs = 0.0;
};

} // namespace game
