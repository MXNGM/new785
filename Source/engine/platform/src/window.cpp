#include "te/platform/window.hpp"

#include "te/core/log.hpp"

#include <GLFW/glfw3.h>

namespace te::platform {
namespace {

int g_glfwUsers = 0;

void glfwErrorCallback(int code, const char* description) {
    TE_LOG_ERROR("platform", "GLFW error {}: {}", code, description);
}

Window* fromNative(GLFWwindow* w) { return static_cast<Window*>(glfwGetWindowUserPointer(w)); }

void keyCallback(GLFWwindow* w, int key, int /*scancode*/, int action, int mods) {
    if (action == GLFW_REPEAT) {
        return;
    }
    fromNative(w)->input().onKey(key, action == GLFW_PRESS, static_cast<Mod>(mods));
}

void mouseButtonCallback(GLFWwindow* w, int button, int action, int mods) {
    fromNative(w)->input().onMouseButton(button, action == GLFW_PRESS, static_cast<Mod>(mods));
}

void cursorPosCallback(GLFWwindow* w, double x, double y) { fromNative(w)->input().onMouseMove(x, y); }

void scrollCallback(GLFWwindow* w, double /*dx*/, double dy) { fromNative(w)->input().onScroll(dy); }

void focusCallback(GLFWwindow* w, int focused) {
    if (!focused) {
        fromNative(w)->input().onFocusLost();
    }
}

} // namespace

Result<std::unique_ptr<Window>> Window::create(const WindowDesc& desc) {
    if (g_glfwUsers == 0) {
        glfwSetErrorCallback(glfwErrorCallback);
        if (!glfwInit()) {
            return Error{"glfwInit failed"};
        }
    }
    ++g_glfwUsers;

    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, desc.debugContext ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);   // depth goes into our own render targets
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);

    GLFWwindow* native = glfwCreateWindow(desc.width, desc.height, desc.title.c_str(), nullptr, nullptr);
    if (!native) {
        if (--g_glfwUsers == 0) {
            glfwTerminate();
        }
        return Error{"Could not create a window with an OpenGL 4.5 core context. "
                     "Update the graphics driver; a GPU with OpenGL 4.5 is required."};
    }

    std::unique_ptr<Window> window(new Window());
    window->m_window = native;
    glfwSetWindowUserPointer(native, window.get());
    glfwMakeContextCurrent(native);

    // Our callbacks are installed first; ImGui (installed later) chains to them.
    glfwSetKeyCallback(native, keyCallback);
    glfwSetMouseButtonCallback(native, mouseButtonCallback);
    glfwSetCursorPosCallback(native, cursorPosCallback);
    glfwSetScrollCallback(native, scrollCallback);
    glfwSetWindowFocusCallback(native, focusCallback);

    window->setVsync(desc.vsync);
    TE_LOG_INFO("platform", "Window created {}x{}", desc.width, desc.height);
    return window;
}

Window::~Window() {
    if (m_window) {
        glfwDestroyWindow(m_window);
    }
    if (--g_glfwUsers == 0) {
        glfwTerminate();
    }
}

void Window::pollEvents() {
    m_input.beginFrame();
    glfwPollEvents();
}

void Window::swapBuffers() { glfwSwapBuffers(m_window); }

bool Window::shouldClose() const { return glfwWindowShouldClose(m_window) != 0; }

void Window::requestClose() { glfwSetWindowShouldClose(m_window, GLFW_TRUE); }

void Window::setVsync(bool enabled) {
    m_vsync = enabled;
    glfwSwapInterval(enabled ? 1 : 0);
}

void Window::setTitle(const std::string& title) { glfwSetWindowTitle(m_window, title.c_str()); }

void Window::setFullscreen(bool fullscreen) {
    if (fullscreen == m_fullscreen) return;
    if (fullscreen) {
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        if (!mode) return;
        glfwGetWindowPos(m_window, &m_windowedX, &m_windowedY);
        glfwGetWindowSize(m_window, &m_windowedW, &m_windowedH);
        glfwSetWindowMonitor(m_window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(m_window, nullptr, m_windowedX, m_windowedY, m_windowedW, m_windowedH, 0);
    }
    m_fullscreen = fullscreen;
    glfwSwapInterval(m_vsync ? 1 : 0);
}

void Window::setCursorCaptured(bool captured) {
    if (captured == m_cursorCaptured) {
        return;
    }
    m_cursorCaptured = captured;
    glfwSetInputMode(m_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (captured && glfwRawMouseMotionSupported()) {
        glfwSetInputMode(m_window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }
}

Extent Window::framebufferSize() const {
    Extent e;
    glfwGetFramebufferSize(m_window, &e.width, &e.height);
    return e;
}

Extent Window::windowSize() const {
    Extent e;
    glfwGetWindowSize(m_window, &e.width, &e.height);
    return e;
}

bool Window::isMinimized() const { return glfwGetWindowAttrib(m_window, GLFW_ICONIFIED) != 0; }

GlProcLoader Window::glProcLoader() const noexcept { return &glfwGetProcAddress; }

} // namespace te::platform
