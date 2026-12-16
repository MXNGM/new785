#pragma once

// ActionMap: key bindings ("bindy"). The game defines its own action enum and asks
// "is action X triggered?" instead of reading keys directly, so bindings can be
// changed in settings and different contexts (walking, cab, editor) can have
// different maps.

#include "te/core/types.hpp"
#include "te/platform/input.hpp"
#include "te/platform/keys.hpp"

#include <vector>

namespace te::platform {

using ActionId = u16;

struct Binding {
    ActionId action = 0;
    Key key = Key::Unknown;
    Mod mods = Mod::None; // modifiers that must be held
};

class ActionMap {
public:
    template <typename E>
    void bind(E action, Key key, Mod mods = Mod::None) {
        bindRaw(static_cast<ActionId>(action), key, mods);
    }
    template <typename E>
    [[nodiscard]] bool isDown(E action, const Input& input) const noexcept {
        return isDownRaw(static_cast<ActionId>(action), input);
    }
    template <typename E>
    [[nodiscard]] bool wasPressed(E action, const Input& input) const noexcept {
        return wasPressedRaw(static_cast<ActionId>(action), input);
    }

    void bindRaw(ActionId action, Key key, Mod mods);
    void clear() noexcept { m_bindings.clear(); }
    [[nodiscard]] bool isDownRaw(ActionId action, const Input& input) const noexcept;
    [[nodiscard]] bool wasPressedRaw(ActionId action, const Input& input) const noexcept;
    [[nodiscard]] const std::vector<Binding>& bindings() const noexcept { return m_bindings; }

private:
    std::vector<Binding> m_bindings;
};

} // namespace te::platform
