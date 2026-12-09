#include "te/core/arena.hpp"

#include "te/core/assert.hpp"

#include <algorithm>

namespace te {

LinearArena::LinearArena(usize capacityBytes)
    : m_buffer(std::make_unique<std::byte[]>(capacityBytes)), m_capacity(capacityBytes) {}

void* LinearArena::allocate(usize size, usize alignment) {
    TE_ASSERT(alignment != 0 && (alignment & (alignment - 1)) == 0);

    const auto base = reinterpret_cast<std::uintptr_t>(m_buffer.get());
    const std::uintptr_t current = base + m_offset;
    const std::uintptr_t aligned = (current + (alignment - 1)) & ~(static_cast<std::uintptr_t>(alignment) - 1);
    const usize newOffset = static_cast<usize>(aligned - base) + size;

    if (newOffset > m_capacity) {
        TE_ASSERT_MSG(false, "LinearArena out of memory");
        return nullptr;
    }
    m_offset = newOffset;
    m_highWater = std::max(m_highWater, m_offset);
    return reinterpret_cast<void*>(aligned);
}

} // namespace te
