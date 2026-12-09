#include "te/platform/action_map.hpp"

namespace te::platform {

void ActionMap::bindRaw(ActionId action, Key key, Mod mods) { m_bindings.push_back({action, key, mods}); }

bool ActionMap::isDownRaw(ActionId action, const Input& input) const noexcept {
    for (const Binding& b : m_bindings) {
        if (b.action == action && input.isDown(b.key) && hasAll(input.modifiers(), b.mods)) {
            return true;
        }
    }
    return false;
}

bool ActionMap::wasPressedRaw(ActionId action, const Input& input) const noexcept {
    for (const Binding& b : m_bindings) {
        if (b.action == action && input.wasPressed(b.key) && hasAll(input.modifiers(), b.mods)) {
            return true;
        }
    }
    return false;
}

} // namespace te::platform
