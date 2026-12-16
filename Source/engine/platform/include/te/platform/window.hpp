#pragma once

// Application window (GLFW underneath, hidden from users of this header).
// For now it creates an OpenGL 4.5 core context; a Vulkan path will create the
// window without a context and hand the native handle to the Vulkan backend.

#include "te/core/result.hpp"
#include "te/core/types.hpp"
#include "te/platform/input.hpp"

#include <memory>
#include <string>

struct GLFWwindow;

namespace te::platform {

struct WindowDesc {
    std::string title = "785";
    i32 width = 1600;
    i32 height = 900;
    bool vsync = true;
    bool debugContext = false; // OpenGL debug context (KHR_debug messages)
};

struct Extent {
    i32 width = 0;
    i32 height = 0;
};

// Signature compatible with glad's GLADloadfunc.
using GlProc = void (*)();
using GlProcLoader = GlProc (*)(const char* name);

class Window {
public:
    [[nodiscard]] static Result<std::unique_ptr<Window>> create(const WindowDesc& desc);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Clears per-frame input flags, then processes OS events.
    void pollEvents();
    void swapBuffers();

    [[nodiscard]] bool shouldClose() const;
    void requestClose();

    void setVsync(bool enabled);
    [[nodiscard]] bool vsync() const noexcept { return m_vsync; }

    void setTitle(const std::string& title);
    void setFullscreen(bool fullscreen);
    [[nodiscard]] bool fullscreen() const noexcept { return m_fullscreen; }
    // Hides and locks the cursor (mouse look) or releases it.
    void setCursorCaptured(bool captured);
    [[nodiscard]] bool cursorCaptured() const noexcept { return m_cursorCaptured; }
    [[nodiscard]] Extent framebufferSize() const;
    // Size in screen coordinates (the space of mouse positions).
    [[nodiscard]] Extent windowSize() const;
    [[nodiscard]] bool isMinimized() const;

    [[nodiscard]] Input& input() noexcept { return m_input; }
    [[nodiscard]] const Input& input() const noexcept { return m_input; }

    [[nodiscard]] GlProcLoader glProcLoader() const noexcept;
    // Native handle for backends (ImGui platform backend, later Vulkan surface).
    [[nodiscard]] GLFWwindow* nativeHandle() const noexcept { return m_window; }

private:
    Window() = default;

    GLFWwindow* m_window = nullptr;
    Input m_input;
    bool m_vsync = true;
    bool m_cursorCaptured = false;
    bool m_fullscreen = false;
    i32 m_windowedX = 100, m_windowedY = 100, m_windowedW = 1600, m_windowedH = 900;
};

} // namespace te::platform
