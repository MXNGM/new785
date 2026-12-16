#pragma once

// Handle<Tag>: a 32-bit generational reference to an engine resource.
// 20 bits of index (~1M live objects per pool) + 12 bits of generation.
// Value 0 is always invalid (generations start at 1), so a default handle is null.
// Unlike pointers, handles can be stored, serialized and sent over the network,
// and a stale handle is detected instead of dangling.
//
// HandlePool<T>: owns objects addressed by handles. Simple free-list slot pool;
// objects are not contiguous by liveness (good enough until profiling says otherwise).

#include "te/core/assert.hpp"
#include "te/core/types.hpp"

#include <compare>
#include <optional>
#include <utility>
#include <vector>

namespace te {

template <typename Tag>
struct Handle {
    static constexpr u32 kIndexBits = 20;
    static constexpr u32 kGenerationBits = 12;
    static constexpr u32 kIndexMask = (1u << kIndexBits) - 1u;
    static constexpr u32 kGenerationMask = (1u << kGenerationBits) - 1u;
    static constexpr u32 kMaxIndex = kIndexMask;

    u32 value = 0;

    [[nodiscard]] static constexpr Handle make(u32 index, u32 generation) noexcept {
        return Handle{(generation & kGenerationMask) << kIndexBits | (index & kIndexMask)};
    }

    [[nodiscard]] constexpr u32 index() const noexcept { return value & kIndexMask; }
    [[nodiscard]] constexpr u32 generation() const noexcept { return value >> kIndexBits; }
    [[nodiscard]] constexpr bool isNull() const noexcept { return value == 0; }
    constexpr explicit operator bool() const noexcept { return value != 0; }

    constexpr auto operator<=>(const Handle&) const = default;
};

template <typename T, typename Tag = T>
class HandlePool {
public:
    using HandleType = Handle<Tag>;

    explicit HandlePool(usize reserve = 0) {
        m_slots.reserve(reserve);
        m_free.reserve(reserve);
    }

    template <typename... Args>
    [[nodiscard]] HandleType create(Args&&... args) {
        u32 index = 0;
        if (!m_free.empty()) {
            index = m_free.back();
            m_free.pop_back();
        } else {
            TE_ASSERT_MSG(m_slots.size() <= HandleType::kMaxIndex, "HandlePool is full");
            index = static_cast<u32>(m_slots.size());
            m_slots.emplace_back();
        }
        Slot& slot = m_slots[index];
        slot.value.emplace(std::forward<Args>(args)...);
        ++m_liveCount;
        return HandleType::make(index, slot.generation);
    }

    // Destroys the object. Returns false if the handle was stale or null.
    bool destroy(HandleType handle) {
        Slot* slot = findSlot(handle);
        if (!slot) {
            return false;
        }
        slot->value.reset();
        // Bump generation; skip 0 so that a handle is never all-zero (null).
        slot->generation = (slot->generation + 1) & HandleType::kGenerationMask;
        if (slot->generation == 0) {
            slot->generation = 1;
        }
        m_free.push_back(handle.index());
        --m_liveCount;
        return true;
    }

    [[nodiscard]] T* get(HandleType handle) {
        Slot* slot = findSlot(handle);
        return slot ? &*slot->value : nullptr;
    }
    [[nodiscard]] const T* get(HandleType handle) const {
        const Slot* slot = const_cast<HandlePool*>(this)->findSlot(handle);
        return slot ? &*slot->value : nullptr;
    }

    [[nodiscard]] bool isValid(HandleType handle) const { return get(handle) != nullptr; }
    [[nodiscard]] usize size() const noexcept { return m_liveCount; }

    // Calls f(handle, object) for every live object.
    template <typename F>
    void forEach(F&& f) {
        for (u32 i = 0; i < m_slots.size(); ++i) {
            Slot& slot = m_slots[i];
            if (slot.value) {
                f(HandleType::make(i, slot.generation), *slot.value);
            }
        }
    }

private:
    struct Slot {
        std::optional<T> value;
        u32 generation = 1;
    };

    Slot* findSlot(HandleType handle) {
        if (handle.isNull() || handle.index() >= m_slots.size()) {
            return nullptr;
        }
        Slot& slot = m_slots[handle.index()];
        if (!slot.value || slot.generation != handle.generation()) {
            return nullptr;
        }
        return &slot;
    }

    std::vector<Slot> m_slots;
    std::vector<u32> m_free;
    usize m_liveCount = 0;
};

} // namespace te
