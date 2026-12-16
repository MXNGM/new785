#pragma once

// CPU-side texture with a full mip chain, ready for upload. Loaded from DDS
// (block-compressed, produced offline by tools/texcook), so the game never
// compresses or generates mips at runtime.

#include "te/core/result.hpp"
#include "te/rhi/types.hpp"

#include <filesystem>
#include <span>
#include <vector>

namespace te::assets {

struct TextureData {
    rhi::Format format = rhi::Format::Unknown;
    u32 width = 0;
    u32 height = 0;
    std::vector<std::vector<u8>> mips; // mips[0] = full resolution

    [[nodiscard]] usize totalBytes() const noexcept {
        usize n = 0;
        for (const auto& m : mips) n += m.size();
        return n;
    }
};

// Supports DX10-header DDS (BC1/3/4/5/7, RGBA8) and legacy FourCC DXT1/DXT5/ATI1/ATI2.
[[nodiscard]] Result<TextureData> readDds(std::span<const u8> bytes);
[[nodiscard]] Result<TextureData> loadDds(const std::filesystem::path& path);

// Always writes a DX10 header.
[[nodiscard]] std::vector<u8> writeDds(const TextureData& texture);

// Mip 0 as RGBA8 (BC1, BC3, RGBA8 only), e.g. to bake impostors on the CPU.
[[nodiscard]] Result<std::vector<u8>> decodeRgba8(const TextureData& texture);

// 1x1 texture of one RGBA8 color (fallbacks).
[[nodiscard]] TextureData solidColorTexture(u8 r, u8 g, u8 b, u8 a = 255);

} // namespace te::assets
