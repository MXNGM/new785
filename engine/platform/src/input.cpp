#include "te/platform/input.hpp"

namespace te::platform {
namespace {

template <typename Array>
bool test(const Array& states, int index, u8 bit) noexcept {
    return index >= 0 && index < static_cast<int>(states.size()) && (states[static_cast<usize>(index)] & bit) != 0;
}

template <typename Array>
void apply(Array& states, int index, bool pressed, u8 downBit, u8 pressedBit, u8 releasedBit) noexcept {
    if (index < 0 || index >= static_cast<int>(states.size())) {
        return;
    }
    u8& s = states[static_cast<usize>(index)];
    if (pressed) {
        if (!(s & downBit)) {
            s |= pressedBit;
        }
        s |= downBit;
    } else {
        if (s & downBit) {
            s |= releasedBit;
        }
        s &= static_cast<u8>(~downBit);
    }
}

} // namespace

void Input::beginFrame() noexcept {
    for (u8& s : m_keys) {
        s &= kDown;
    }
    for (u8& s : m_buttons) {
        s &= kDown;
    }
    m_mouseDeltaX = 0.0;
    m_mouseDeltaY = 0.0;
    m_scrollY = 0.0;
}

bool Input::isDown(Key key) const noexcept { return test(m_keys, static_cast<int>(key), kDown); }
bool Input::wasPressed(Key key) const noexcept { return test(m_keys, static_cast<int>(key), kPressed); }
bool Input::wasReleased(Key key) const noexcept { return test(m_keys, static_cast<int>(key), kReleased); }

bool Input::isDown(MouseButton b) const noexcept { return test(m_buttons, static_cast<int>(b), kDown); }
bool Input::wasPressed(MouseButton b) const noexcept { return test(m_buttons, static_cast<int>(b), kPressed); }
bool Input::wasReleased(MouseButton b) const noexcept { return test(m_buttons, static_cast<int>(b), kReleased); }

void Input::onKey(int key, bool pressed, Mod mods) noexcept {
    apply(m_keys, key, pressed, kDown, kPressed, kReleased);
    m_mods = mods;
}

void Input::onMouseButton(int button, bool pressed, Mod mods) noexcept {
    apply(m_buttons, button, pressed, kDown, kPressed, kReleased);
    m_mods = mods;
}

void Input::onMouseMove(f64 x, f64 y) noexcept {
    if (m_hasMousePos) {
        m_mouseDeltaX += x - m_mouseX;
        m_mouseDeltaY += y - m_mouseY;
    }
    m_mouseX = x;
    m_mouseY = y;
    m_hasMousePos = true;
}

void Input::onScroll(f64 dy) noexcept { m_scrollY += dy; }

void Input::onFocusLost() noexcept {
    // Release everything so keys do not get "stuck" after alt-tab.
    for (int i = 0; i < kKeyCount; ++i) {
        apply(m_keys, i, false, kDown, kPressed, kReleased);
    }
    for (int i = 0; i < kMouseButtonCount; ++i) {
        apply(m_buttons, i, false, kDown, kPressed, kReleased);
    }
    m_mods = Mod::None;
}

} // namespace te::platform
