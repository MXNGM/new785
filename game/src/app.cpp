#include "app.hpp"

#include "te/core/log.hpp"
#include "te/core/profiler.hpp"

#include <imgui.h>

using te::platform::Key;

namespace game {

bool App::init() {
    te::platform::WindowDesc wd;
    wd.title = "785";
#if defined(TE_ENABLE_ASSERTS)
    wd.debugContext = true;
#endif
    auto window = te::platform::Window::create(wd);
    if (!window) {
        TE_LOG_ERROR("app", "{}", window.error().message);
        return false;
    }
    m_window = std::move(window).value();

    auto device = te::rhi::gl::Device::create({.loader = m_window->glProcLoader(), .debug = wd.debugContext});
    if (!device) {
        TE_LOG_ERROR("app", "{}", device.error().message);
        return false;
    }
    m_device = std::move(device).value();
    m_ui = std::make_unique<te::debugui::DebugUi>(*m_window);

    m_actions.bind(Action::ThrottleUp, Key::W);
    m_actions.bind(Action::ThrottleUp, Key::KpAdd);
    m_actions.bind(Action::ThrottleDown, Key::S);
    m_actions.bind(Action::ThrottleDown, Key::KpSubtract);
    m_actions.bind(Action::TogglePause, Key::P);
    m_actions.bind(Action::ToggleVsync, Key::V);
    m_actions.bind(Action::ToggleDebugPanel, Key::F1);
    m_actions.bind(Action::Quit, Key::Escape);
    return true;
}

void App::handleInput() {
    const auto& in = m_window->input();
    if (m_ui->wantsKeyboard()) {
        return;
    }
    // Commands apply at the next simulated tick.
    const te::TickIndex nextTick = m_sim.currentTick() + 1;
    const DemoState& st = m_sim.state();

    if (m_actions.wasPressed(Action::ThrottleUp, in)) {
        m_commands.push(nextTick, 0, SetThrottleCommand{static_cast<te::i8>(st.notch + 1)});
    }
    if (m_actions.wasPressed(Action::ThrottleDown, in)) {
        m_commands.push(nextTick, 0, SetThrottleCommand{static_cast<te::i8>(st.notch - 1)});
    }
    if (m_actions.wasPressed(Action::TogglePause, in)) {
        m_commands.push(nextTick, 0, SetPausedCommand{!st.paused});
    }
    // Local (non-simulation) actions: not commands.
    if (m_actions.wasPressed(Action::ToggleVsync, in)) {
        m_window->setVsync(!m_window->vsync());
    }
    if (m_actions.wasPressed(Action::ToggleDebugPanel, in)) {
        m_showDebugPanel = !m_showDebugPanel;
    }
    if (m_actions.wasPressed(Action::Quit, in)) {
        m_window->requestClose();
    }
}

void App::updateStats(double frameSeconds, double tickMs, te::u32 ticks) {
    m_frameTimes[m_frameTimeIndex] = static_cast<float>(frameSeconds * 1000.0);
    m_frameTimeIndex = (m_frameTimeIndex + 1) % m_frameTimes.size();

    m_statAccum += frameSeconds;
    ++m_statFrames;
    m_statTicks += static_cast<int>(ticks);
    m_statTickMs += tickMs;
    if (m_statAccum >= 1.0) {
        m_fps = m_statFrames / m_statAccum;
        m_tps = m_statTicks / m_statAccum;
        m_avgTickMs = m_statTicks > 0 ? m_statTickMs / m_statTicks : 0.0;
        m_statAccum = 0.0;
        m_statFrames = m_statTicks = 0;
        m_statTickMs = 0.0;
    }
}

void App::drawDebugPanel(double alpha) {
    // Demo visualization: the loop drawn as a horizontal line, vehicle as a dot.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float y = vp->Pos.y + vp->Size.y * 0.75f;
    const float x0 = vp->Pos.x + 40.f;
    const float x1 = vp->Pos.x + vp->Size.x - 40.f;
    dl->AddLine({x0, y}, {x1, y}, IM_COL32(150, 150, 150, 255), 3.f);
    const auto frac = static_cast<float>(m_sim.interpolatedS(alpha) / DemoSim::kLoopLength);
    dl->AddCircleFilled({x0 + (x1 - x0) * frac, y}, 10.f, IM_COL32(230, 80, 60, 255));

    if (!m_showDebugPanel) {
        return;
    }
    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Debug (F1)");
    ImGui::Text("FPS: %.1f   TPS: %.1f   tick: %.3f ms", m_fps, m_tps, m_avgTickMs);
    ImGui::PlotLines("frame ms", m_frameTimes.data(), static_cast<int>(m_frameTimes.size()),
                     static_cast<int>(m_frameTimeIndex), nullptr, 0.f, 40.f, {0, 60});
    bool vsync = m_window->vsync();
    if (ImGui::Checkbox("VSync (V)", &vsync)) {
        m_window->setVsync(vsync);
    }
    ImGui::Text("Dropped sim time: %.3f s", m_clock.droppedSeconds());

    const auto& info = m_device->info();
    ImGui::SeparatorText("GPU");
    ImGui::TextUnformatted(info.renderer.c_str());
    ImGui::Text("GL %d.%d", info.major, info.minor);
    if (const auto free = m_device->vramAvailableKb(); free >= 0) {
        ImGui::Text("VRAM free: %lld / %lld MB", free / 1024, info.vramTotalKb / 1024);
    }

    const DemoState& st = m_sim.state();
    ImGui::SeparatorText("Demo sim (W/S, P)");
    ImGui::Text("tick %llu   notch %d   v = %.1f km/h   s = %.1f m%s", m_sim.currentTick(), st.notch,
                st.v * 3.6, st.s, st.paused ? "   [PAUSED]" : "");
    ImGui::End();
}

int App::run() {
    if (!init()) {
        return 1;
    }
    TE_LOG_INFO("app", "Running at {} TPS", m_clock.ticksPerSecond());

    double last = te::nowSeconds();
    while (!m_window->shouldClose()) {
        TE_PROFILE_FRAME();
        const double now = te::nowSeconds();
        const double frameSeconds = now - last;
        last = now;

        m_window->pollEvents();
        m_ui->beginFrame();
        handleInput();

        // --- Simulation: fixed 60 Hz ---
        const te::u32 ticks = m_clock.advance(frameSeconds);
        const te::Stopwatch tickTimer;
        for (te::u32 i = 0; i < ticks; ++i) {
            TE_PROFILE_ZONE_N("SimTick");
            m_sim.tick(m_clock.tickSeconds(), m_commands);
        }
        updateStats(frameSeconds, tickTimer.elapsedMs(), ticks);

        // --- Render ---
        {
            TE_PROFILE_ZONE_N("Render");
            const auto fb = m_window->framebufferSize();
            drawDebugPanel(m_clock.alpha());
            m_device->beginFrame(fb.width, fb.height, {0.10f, 0.12f, 0.14f, 1.f});
            m_ui->endFrame();
        }
        m_window->swapBuffers();
    }
    m_ui.reset();
    m_device.reset();
    m_window.reset();
    return 0;
}

} // namespace game
