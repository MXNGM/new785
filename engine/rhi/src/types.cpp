#include "te/rhi/types.hpp"

#include <algorithm>

namespace te::rhi {

bool isCompressed(Format f) noexcept {
    switch (f) {
    case Format::BC1_SRGB:
    case Format::BC3_SRGB:
    case Format::BC4_UNORM:
    case Format::BC5_UNORM:
    case Format::BC7_SRGB: return true;
    default: return false;
    }
}

u32 formatBytesPerBlock(Format f) noexcept {
    switch (f) {
    case Format::R8_UNORM: return 1;
    case Format::RG8_UNORM:
    case Format::R16F: return 2;
    case Format::RGBA8_UNORM:
    case Format::RGBA8_SRGB:
    case Format::RG16F:
    case Format::R32F:
    case Format::R11G11B10F:
    case Format::R32_UINT:
    case Format::RGB10A2_SNORM:
    case Format::D32F: return 4;
    case Format::RGBA16F:
    case Format::RG32F: return 8;
    case Format::RGB32F: return 12;
    case Format::RGBA32F: return 16;
    case Format::BC1_SRGB:
    case Format::BC4_UNORM: return 8;   // per 4x4 block
    case Format::BC3_SRGB:
    case Format::BC5_UNORM:
    case Format::BC7_SRGB: return 16;   // per 4x4 block
    case Format::Unknown: return 0;
    }
    return 0;
}

usize textureLevelSize(Format f, u32 width, u32 height) noexcept {
    if (isCompressed(f)) {
        const usize bw = std::max(1u, (width + 3) / 4);
        const usize bh = std::max(1u, (height + 3) / 4);
        return bw * bh * formatBytesPerBlock(f);
    }
    return static_cast<usize>(width) * height * formatBytesPerBlock(f);
}

} // namespace te::rhi
