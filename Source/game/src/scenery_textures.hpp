#pragma once

// Small PSX textures of the scenery (assets/pack/<pack>/<type>/<name>.dds, made by tools/psx_textures.py).
// A missing file falls back to one plain colour, so the game still runs without the assets.

#include "asset_packs.hpp"

#include "te/assets/texture_data.hpp"
#include "te/core/log.hpp"
#include "te/render/renderer.hpp"

#include <filesystem>
#include <string>

namespace game {

inline te::rhi::TextureHandle loadSceneryTexture(te::render::Renderer& renderer, const std::filesystem::path& assetsDir,
                                                 std::string_view type, const std::string& relative, te::u8 r, te::u8 g, te::u8 b) {
    auto tex = te::assets::loadDds(findAsset(assetsDir, type, relative));
    if (!tex) {
        TE_LOG_WARN("app", "{} (using a plain colour)", tex.error().message);
        return renderer.createTexture(te::assets::solidColorTexture(r, g, b), relative);
    }
    return renderer.createTexture(tex.value(), relative);
}

} // namespace game
