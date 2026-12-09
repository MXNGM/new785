#include "te/assets/texture_data.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace te::assets {
namespace {

constexpr u32 fourCC(char a, char b, char c, char d) {
    return static_cast<u32>(a) | (static_cast<u32>(b) << 8) | (static_cast<u32>(c) << 16) |
           (static_cast<u32>(d) << 24);
}

constexpr u32 kMagic = fourCC('D', 'D', 'S', ' ');
constexpr u32 kDdpfFourCC = 0x4;
constexpr u32 kDdsdCaps = 0x1, kDdsdHeight = 0x2, kDdsdWidth = 0x4, kDdsdPixelFormat = 0x1000,
              kDdsdMipMapCount = 0x20000, kDdsdLinearSize = 0x80000;
constexpr u32 kCapsTexture = 0x1000, kCapsComplex = 0x8, kCapsMipmap = 0x400000;

#pragma pack(push, 1)
struct PixelFormat {
    u32 size, flags, fourCC, rgbBitCount, rMask, gMask, bMask, aMask;
};
struct Header {
    u32 size, flags, height, width, pitchOrLinearSize, depth, mipMapCount;
    u32 reserved1[11];
    PixelFormat pixelFormat;
    u32 caps, caps2, caps3, caps4, reserved2;
};
struct HeaderDx10 {
    u32 dxgiFormat, resourceDimension, miscFlag, arraySize, miscFlags2;
};
#pragma pack(pop)
static_assert(sizeof(Header) == 124 && sizeof(HeaderDx10) == 20);

struct DxgiMap {
    u32 dxgi;
    rhi::Format format;
};
// Color formats are treated as sRGB albedo; BC4/BC5 as linear data (masks, normals).
constexpr DxgiMap kDxgi[] = {
    {28, rhi::Format::RGBA8_UNORM}, {29, rhi::Format::RGBA8_SRGB}, {71, rhi::Format::BC1_SRGB},
    {72, rhi::Format::BC1_SRGB},    {77, rhi::Format::BC3_SRGB},   {78, rhi::Format::BC3_SRGB},
    {80, rhi::Format::BC4_UNORM},   {83, rhi::Format::BC5_UNORM},  {98, rhi::Format::BC7_SRGB},
    {99, rhi::Format::BC7_SRGB},
};

u32 toDxgi(rhi::Format f) {
    switch (f) {
    case rhi::Format::RGBA8_UNORM: return 28;
    case rhi::Format::RGBA8_SRGB: return 29;
    case rhi::Format::BC1_SRGB: return 72;
    case rhi::Format::BC3_SRGB: return 78;
    case rhi::Format::BC4_UNORM: return 80;
    case rhi::Format::BC5_UNORM: return 83;
    case rhi::Format::BC7_SRGB: return 99;
    default: return 0;
    }
}

} // namespace

Result<TextureData> readDds(std::span<const u8> bytes) {
    if (bytes.size() < 4 + sizeof(Header)) {
        return Error{"DDS: file too small"};
    }
    u32 magic = 0;
    std::memcpy(&magic, bytes.data(), 4);
    Header h{};
    std::memcpy(&h, bytes.data() + 4, sizeof(Header));
    if (magic != kMagic || h.size != 124) {
        return Error{"DDS: bad magic/header"};
    }
    usize offset = 4 + sizeof(Header);

    TextureData tex;
    tex.width = h.width;
    tex.height = h.height;
    if ((h.pixelFormat.flags & kDdpfFourCC) && h.pixelFormat.fourCC == fourCC('D', 'X', '1', '0')) {
        if (bytes.size() < offset + sizeof(HeaderDx10)) {
            return Error{"DDS: truncated DX10 header"};
        }
        HeaderDx10 dx{};
        std::memcpy(&dx, bytes.data() + offset, sizeof(dx));
        offset += sizeof(dx);
        if (dx.resourceDimension != 3 || dx.arraySize > 1) {
            return Error{"DDS: only single 2D textures are supported"};
        }
        for (const DxgiMap& m : kDxgi) {
            if (m.dxgi == dx.dxgiFormat) tex.format = m.format;
        }
    } else if (h.pixelFormat.flags & kDdpfFourCC) {
        switch (h.pixelFormat.fourCC) {
        case fourCC('D', 'X', 'T', '1'): tex.format = rhi::Format::BC1_SRGB; break;
        case fourCC('D', 'X', 'T', '5'): tex.format = rhi::Format::BC3_SRGB; break;
        case fourCC('A', 'T', 'I', '1'):
        case fourCC('B', 'C', '4', 'U'): tex.format = rhi::Format::BC4_UNORM; break;
        case fourCC('A', 'T', 'I', '2'):
        case fourCC('B', 'C', '5', 'U'): tex.format = rhi::Format::BC5_UNORM; break;
        default: break;
        }
    }
    if (tex.format == rhi::Format::Unknown) {
        return Error{"DDS: unsupported pixel format"};
    }

    const u32 mipCount = std::max(1u, (h.flags & kDdsdMipMapCount) ? h.mipMapCount : 1u);
    for (u32 m = 0; m < mipCount; ++m) {
        const usize size = rhi::textureLevelSize(tex.format, std::max(1u, tex.width >> m), std::max(1u, tex.height >> m));
        if (offset + size > bytes.size()) {
            return Error{"DDS: truncated mip data"};
        }
        tex.mips.emplace_back(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                              bytes.begin() + static_cast<std::ptrdiff_t>(offset + size));
        offset += size;
    }
    return tex;
}

Result<TextureData> loadDds(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return Error{"Cannot open " + path.string()};
    }
    const auto size = static_cast<usize>(in.tellg());
    std::vector<u8> bytes(size);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    auto tex = readDds(bytes);
    if (!tex) {
        return Error{path.string() + ": " + tex.error().message};
    }
    return tex;
}

std::vector<u8> writeDds(const TextureData& tex) {
    Header h{};
    h.size = 124;
    h.flags = kDdsdCaps | kDdsdHeight | kDdsdWidth | kDdsdPixelFormat | kDdsdMipMapCount | kDdsdLinearSize;
    h.height = tex.height;
    h.width = tex.width;
    h.pitchOrLinearSize = tex.mips.empty() ? 0 : static_cast<u32>(tex.mips[0].size());
    h.mipMapCount = static_cast<u32>(tex.mips.size());
    h.pixelFormat.size = 32;
    h.pixelFormat.flags = kDdpfFourCC;
    h.pixelFormat.fourCC = fourCC('D', 'X', '1', '0');
    h.caps = kCapsTexture | (tex.mips.size() > 1 ? (kCapsComplex | kCapsMipmap) : 0);
    HeaderDx10 dx{toDxgi(tex.format), 3, 0, 1, 0};

    std::vector<u8> out(4 + sizeof(h) + sizeof(dx));
    std::memcpy(out.data(), &kMagic, 4);
    std::memcpy(out.data() + 4, &h, sizeof(h));
    std::memcpy(out.data() + 4 + sizeof(h), &dx, sizeof(dx));
    for (const auto& m : tex.mips) {
        out.insert(out.end(), m.begin(), m.end());
    }
    return out;
}

TextureData solidColorTexture(u8 r, u8 g, u8 b, u8 a) {
    TextureData t;
    t.format = rhi::Format::RGBA8_SRGB;
    t.width = t.height = 1;
    t.mips.push_back({r, g, b, a});
    return t;
}

} // namespace te::assets
