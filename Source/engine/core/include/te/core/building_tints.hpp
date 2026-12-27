#pragma once

#include <array>
#include <string_view>

namespace te {

// Wall tints for buildings with a building:colour tag: hex rrggbb as written after '@' in the class of a "bld.<class>@<hex>" line.
// The generator picks the nearest of these, the game makes one tinted facade material per entry.
inline constexpr std::array<std::string_view, 10> kBuildingTints{"f0f0f0", "e8dcb0", "e8c860", "d89050", "b84a3a",
                                                                  "8a6040", "a0a0a0", "7a9a70", "7090b8", "d8a0a0"};

} // namespace te
