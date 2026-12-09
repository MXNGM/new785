#pragma once

// CommandQueue<Command>: every change of game state goes through here.
// Input/UI/network push commands stamped with the tick they apply to; the
// simulation consumes them at that tick, in push order. Commands must be POD
// (trivially copyable) so they can be serialized and sent over the network.

#include "te/core/types.hpp"

#include <type_traits>
#include <vector>

namespace te::sim {

template <typename Command>
    requires std::is_trivially_copyable_v<Command>
class CommandQueue {
public:
    struct Entry {
        TickIndex tick = 0;
        PlayerId player = 0;
        Command command{};
    };

    explicit CommandQueue(usize reserve = 256) { m_entries.reserve(reserve); }

    void push(TickIndex tick, PlayerId player, const Command& command) {
        m_entries.push_back(Entry{tick, player, command});
    }

    // Calls f(const Entry&) for every command due at or before `tick` (late commands
    // are applied now rather than dropped), then removes them. Stable order.
    template <typename F>
    void consume(TickIndex tick, F&& f) {
        usize keep = 0;
        for (usize i = 0; i < m_entries.size(); ++i) {
            if (m_entries[i].tick <= tick) {
                f(static_cast<const Entry&>(m_entries[i]));
            } else {
                m_entries[keep++] = m_entries[i];
            }
        }
        m_entries.resize(keep);
    }

    [[nodiscard]] usize size() const noexcept { return m_entries.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_entries.empty(); }

private:
    std::vector<Entry> m_entries;
};

} // namespace te::sim
