#pragma once

#include "te/core/types.hpp"

namespace te::platform {

// Resident memory of this process (working set), 0 if unknown.
[[nodiscard]] u64 processMemoryBytes() noexcept;

} // namespace te::platform
