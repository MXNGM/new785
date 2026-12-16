#pragma once

#include "te/core/result.hpp"

#include <filesystem>

namespace te {

// Finds the game's "assets" directory: $TE_ASSETS_DIR, else walks up from the
// working directory and from the executable's directory.
[[nodiscard]] Result<std::filesystem::path> findAssetsDirectory();

} // namespace te
