#pragma once

// LinearArena: bump allocator with a fixed capacity, reset in O(1).
// Used for per-frame and per-tick scratch memory (FrameArena / TickArena), so that
// the hot loop never touches the general-purpose heap.
// Only trivially destructible types: reset() does not run destructors.

#include "te/core/types.hpp"

#include <memory>
#include <new>
#include <span>
#include <type_traits>

namespace te {

class LinearArena {
public:
    explicit LinearArena(usize capacityBytes);

    LinearArena(const LinearArena&) = delete;
    LinearArena& operator=(const LinearArena&) = delete;
    LinearArena(LinearArena&&) noexcept = default;
    LinearArena& operator=(LinearArena&&) noexcept = default;

    // Returns nullptr (and asserts) when out of space.
    [[nodiscard]] void* allocate(usize size, usize alignment);

    template <typename T>
        requires std::is_trivially_destructible_v<T> && std::is_default_constructible_v<T>
    [[nodiscard]] std::span<T> allocArray(usize count) {
        void* memory = allocate(sizeof(T) * count, alignof(T));
        if (!memory) {
            return {};
        }
        T* first = static_cast<T*>(memory);
        for (usize i = 0; i < count; ++i) {
            ::new (static_cast<void*>(first + i)) T{};
        }
        return {first, count};
    }

    void reset() noexcept { m_offset = 0; }

    [[nodiscard]] usize used() const noexcept { return m_offset; }
    [[nodiscard]] usize capacity() const noexcept { return m_capacity; }
    [[nodiscard]] usize highWaterMark() const noexcept { return m_highWater; }

private:
    std::unique_ptr<std::byte[]> m_buffer;
    usize m_capacity = 0;
    usize m_offset = 0;
    usize m_highWater = 0;
};

} // namespace te
