#pragma once

// Raw input state for one frame. Filled by the Window's event callbacks.
// Presses that start and end within a single frame are not lost: the
// pressed/released flags are latched until the next beginFrame().

#include "te/core/types.hpp"
#include "te/platform/keys.hpp"

#include <array>

namespace te::platform {

class Input {
public:
    // Call once per frame BEFORE polling events: clears per-frame flags and deltas.
    void beginFrame() noexcept;

    [[nodiscard]] bool isDown(Key key) const noexcept;
    [[nodiscard]] bool wasPressed(Key key) const noexcept;
    [[nodiscard]] bool wasReleased(Key key) const noexcept;

    [[nodiscard]] bool isDown(MouseButton button) const noexcept;
    [[nodiscard]] bool wasPressed(MouseButton button) const noexcept;
    [[nodiscard]] bool wasReleased(MouseButton button) const noexcept;

    [[nodiscard]] Mod modifiers() const noexcept { return m_mods; }
    [[nodiscard]] f64 mouseX() const noexcept { return m_mouseX; }
    [[nodiscard]] f64 mouseY() const noexcept { return m_mouseY; }
    [[nodiscard]] f64 mouseDeltaX() const noexcept { return m_mouseDeltaX; }
    [[nodiscard]] f64 mouseDeltaY() const noexcept { return m_mouseDeltaY; }
    [[nodiscard]] f64 scrollY() const noexcept { return m_scrollY; }

    // --- Called by the platform layer (event callbacks) ---
    void onKey(int key, bool pressed, Mod mods) noexcept;
    void onMouseButton(int button, bool pressed, Mod mods) noexcept;
    void onMouseMove(f64 x, f64 y) noexcept;
    void onScroll(f64 dy) noexcept;
    void onFocusLost() noexcept;

private:
    enum State : u8 { kDown = 1, kPressed = 2, kReleased = 4 };

    std::array<u8, kKeyCount> m_keys{};
    std::array<u8, kMouseButtonCount> m_buttons{};
    Mod m_mods = Mod::None;
    f64 m_mouseX = 0.0;
    f64 m_mouseY = 0.0;
    f64 m_mouseDeltaX = 0.0;
    f64 m_mouseDeltaY = 0.0;
    f64 m_scrollY = 0.0;
    bool m_hasMousePos = false;
};

} // namespace te::platform
