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

namespace {

void decodeColorBlock(const u8* b, u8 out[16][4], bool opaque) {
    const u16 c0 = static_cast<u16>(b[0] | b[1] << 8), c1 = static_cast<u16>(b[2] | b[3] << 8);
    auto rgb = [](u16 c, u8* o) {
        o[0] = static_cast<u8>((c >> 11 & 31) * 255 / 31);
        o[1] = static_cast<u8>((c >> 5 & 63) * 255 / 63);
        o[2] = static_cast<u8>((c & 31) * 255 / 31);
        o[3] = 255;
    };
    u8 p[4][4];
    rgb(c0, p[0]);
    rgb(c1, p[1]);
    for (int k = 0; k < 3; ++k) {
        if (c0 > c1 || opaque) {
            p[2][k] = static_cast<u8>((2 * p[0][k] + p[1][k]) / 3);
            p[3][k] = static_cast<u8>((p[0][k] + 2 * p[1][k]) / 3);
        } else {
            p[2][k] = static_cast<u8>((p[0][k] + p[1][k]) / 2);
            p[3][k] = 0;
        }
    }
    p[2][3] = 255;
    p[3][3] = (c0 > c1 || opaque) ? 255 : 0;
    const u32 bits = static_cast<u32>(b[4] | b[5] << 8 | b[6] << 16 | static_cast<u32>(b[7]) << 24);
    for (int i = 0; i < 16; ++i) {
        const u8* c = p[bits >> (2 * i) & 3];
        for (int k = 0; k < 4; ++k) out[i][k] = c[k];
    }
}

void decodeAlphaBlock(const u8* b, u8 out[16][4]) {
    u8 a[8] = {b[0], b[1]};
    if (a[0] > a[1]) {
        for (int i = 1; i < 7; ++i) a[i + 1] = static_cast<u8>(((7 - i) * a[0] + i * a[1]) / 7);
    } else {
        for (int i = 1; i < 5; ++i) a[i + 1] = static_cast<u8>(((5 - i) * a[0] + i * a[1]) / 5);
        a[6] = 0;
        a[7] = 255;
    }
    u64 bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<u64>(b[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i) out[i][3] = a[bits >> (3 * i) & 7];
}

} // namespace

Result<std::vector<u8>> decodeRgba8(const TextureData& t) {
    if (t.mips.empty() || t.width == 0 || t.height == 0) return Error{"decodeRgba8: empty texture"};
    std::vector<u8> out(static_cast<usize>(t.width) * t.height * 4);
    const std::vector<u8>& src = t.mips[0];
    if (t.format == rhi::Format::RGBA8_UNORM || t.format == rhi::Format::RGBA8_SRGB) {
        if (src.size() < out.size()) return Error{"decodeRgba8: short data"};
        std::copy_n(src.begin(), out.size(), out.begin());
        return out;
    }
    const bool bc3 = t.format == rhi::Format::BC3_SRGB;
    if (!bc3 && t.format != rhi::Format::BC1_SRGB) return Error{"decodeRgba8: unsupported format"};
    const usize blockBytes = bc3 ? 16 : 8;
    const u32 bw = (t.width + 3) / 4, bh = (t.height + 3) / 4;
    if (src.size() < static_cast<usize>(bw) * bh * blockBytes) return Error{"decodeRgba8: short data"};
    for (u32 by = 0; by < bh; ++by) {
        for (u32 bx = 0; bx < bw; ++bx) {
            const u8* b = src.data() + (static_cast<usize>(by) * bw + bx) * blockBytes;
            u8 px[16][4];
            decodeColorBlock(bc3 ? b + 8 : b, px, bc3);
            if (bc3) decodeAlphaBlock(b, px);
            for (int i = 0; i < 16; ++i) {
                const u32 x = bx * 4 + static_cast<u32>(i % 4), y = by * 4 + static_cast<u32>(i / 4);
                if (x >= t.width || y >= t.height) continue;
                std::copy_n(px[i], 4, out.data() + (static_cast<usize>(y) * t.width + x) * 4);
            }
        }
    }
    return out;
}

} // namespace te::assets
