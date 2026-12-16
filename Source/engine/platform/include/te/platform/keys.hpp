#pragma once

// Engine key and mouse button codes. Values intentionally equal GLFW codes, so the
// platform layer maps them with a cast, but nothing above the platform layer
// includes GLFW.

#include "te/core/types.hpp"

namespace te::platform {

enum class Key : i16 {
    Unknown = -1,
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    D0 = 48, D1, D2, D3, D4, D5, D6, D7, D8, D9,
    Semicolon = 59,
    Equal = 61,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    GraveAccent = 96,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    ScrollLock = 281,
    NumLock = 282,
    PrintScreen = 283,
    Pause = 284,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Kp0 = 320, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9,
    KpDecimal = 330,
    KpDivide = 331,
    KpMultiply = 332,
    KpSubtract = 333,
    KpAdd = 334,
    KpEnter = 335,
    KpEqual = 336,
    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
    Menu = 348,
};

inline constexpr int kKeyCount = 349; // GLFW_KEY_LAST + 1

enum class MouseButton : u8 { Left = 0, Right = 1, Middle = 2, Button4 = 3, Button5 = 4 };

inline constexpr int kMouseButtonCount = 8;

// Modifier bit mask (same bits as GLFW_MOD_*).
enum class Mod : u8 { None = 0, Shift = 1, Control = 2, Alt = 4, Super = 8 };

[[nodiscard]] constexpr Mod operator|(Mod a, Mod b) noexcept {
    return static_cast<Mod>(static_cast<u8>(a) | static_cast<u8>(b));
}
[[nodiscard]] constexpr bool hasAll(Mod set, Mod required) noexcept {
    return (static_cast<u8>(set) & static_cast<u8>(required)) == static_cast<u8>(required);
}

} // namespace te::platform
