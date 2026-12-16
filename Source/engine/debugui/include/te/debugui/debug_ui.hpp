#pragma once

// Dear ImGui lifecycle (developer panels, later the in-game editor).
// Currently bound to GLFW + OpenGL3 backends; switches backend with the RHI.

#include "te/platform/window.hpp"

namespace te::debugui {

class DebugUi {
public:
    explicit DebugUi(platform::Window& window);
    ~DebugUi();
    DebugUi(const DebugUi&) = delete;
    DebugUi& operator=(const DebugUi&) = delete;

    void beginFrame();
    void endFrame(); // renders ImGui draw data into the current framebuffer

    // True when ImGui uses the keyboard/mouse; the game should then ignore input.
    [[nodiscard]] bool wantsKeyboard() const;
    [[nodiscard]] bool wantsMouse() const;
};

} // namespace te::debugui
