#pragma once

// Asset packs: assets/pack/<pack>/<type>/<name>. Types: tree, bush, grass, grass_texture, tiling_texture,
// texture, prop, fence, model. Packs are searched in name order; the first match wins.

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <vector>

namespace game {

[[nodiscard]] inline std::vector<std::filesystem::path> assetTypeDirs(const std::filesystem::path& assetsDir, std::string_view type) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(assetsDir / "pack", ec)) {
        const std::filesystem::path dir = e.path() / type;
        if (e.is_directory(ec) && std::filesystem::is_directory(dir, ec)) out.push_back(dir);
    }
    std::sort(out.begin(), out.end());
    return out;
}

[[nodiscard]] inline std::filesystem::path findAsset(const std::filesystem::path& assetsDir, std::string_view type,
                                                     const std::filesystem::path& name) {
    std::error_code ec;
    for (const auto& dir : assetTypeDirs(assetsDir, type))
        if (std::filesystem::exists(dir / name, ec)) return dir / name;
    return assetsDir / "pack" / "<none>" / type / name;
}

} // namespace game
