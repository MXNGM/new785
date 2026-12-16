// texcook: source image -> block-compressed DDS with a full mip chain.
//
//   texcook <input.png|jpg|tga> <output.dds> [--format auto|bc1|bc3|bc4|bc5|rgba] [--linear] [--max-size N]
//
// auto  = BC1 (opaque) or BC3 (has alpha). BC1 is 0.5 byte/pixel: the default for
// albedo, chosen to keep VRAM low on 2 GB cards. Color formats are sRGB unless --linear.

#include "te/assets/texture_data.hpp"

#pragma warning(push, 0)
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_DXT_IMPLEMENTATION
#include <stb_dxt.h>
#pragma warning(pop)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

using te::u32;
using te::u8;
using te::usize;

namespace {

enum class Mode { Auto, BC1, BC3, BC4, BC5, RGBA };

struct Image {
    u32 w = 0, h = 0;
    std::vector<float> px; // RGBA, linear if sRGB source
};

float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float linearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.f / 2.4f) - 0.055f; }

u8 toByte(float v) { return static_cast<u8>(std::clamp(std::lround(v * 255.f), 0L, 255L)); }

Image half(const Image& src) {
    Image dst;
    dst.w = std::max(1u, src.w / 2);
    dst.h = std::max(1u, src.h / 2);
    dst.px.resize(static_cast<usize>(dst.w) * dst.h * 4);
    for (u32 y = 0; y < dst.h; ++y) {
        for (u32 x = 0; x < dst.w; ++x) {
            for (u32 c = 0; c < 4; ++c) {
                float sum = 0.f;
                for (u32 dy = 0; dy < 2; ++dy) {
                    for (u32 dx = 0; dx < 2; ++dx) {
                        const u32 sx = std::min(src.w - 1, x * 2 + dx);
                        const u32 sy = std::min(src.h - 1, y * 2 + dy);
                        sum += src.px[(static_cast<usize>(sy) * src.w + sx) * 4 + c];
                    }
                }
                dst.px[(static_cast<usize>(y) * dst.w + x) * 4 + c] = sum * 0.25f;
            }
        }
    }
    return dst;
}

std::vector<u8> encode(const Image& img, Mode mode, bool srgb) {
    auto texel = [&](u32 x, u32 y, u32 c) {
        x = std::min(x, img.w - 1);
        y = std::min(y, img.h - 1);
        const float v = img.px[(static_cast<usize>(y) * img.w + x) * 4 + c];
        return toByte((srgb && c < 3) ? linearToSrgb(v) : v);
    };
    std::vector<u8> out;
    if (mode == Mode::RGBA) {
        for (u32 y = 0; y < img.h; ++y)
            for (u32 x = 0; x < img.w; ++x)
                for (u32 c = 0; c < 4; ++c) out.push_back(texel(x, y, c));
        return out;
    }
    const u32 bw = (img.w + 3) / 4;
    const u32 bh = (img.h + 3) / 4;
    for (u32 by = 0; by < bh; ++by) {
        for (u32 bx = 0; bx < bw; ++bx) {
            std::array<u8, 64> block{};
            for (u32 i = 0; i < 16; ++i) {
                for (u32 c = 0; c < 4; ++c) {
                    block[i * 4 + c] = texel(bx * 4 + i % 4, by * 4 + i / 4, c);
                }
            }
            u8 dest[16];
            if (mode == Mode::BC1 || mode == Mode::BC3) {
                const int alpha = mode == Mode::BC3 ? 1 : 0;
                stb_compress_dxt_block(dest, block.data(), alpha, STB_DXT_HIGHQUAL);
                out.insert(out.end(), dest, dest + (alpha ? 16 : 8));
            } else if (mode == Mode::BC4) {
                u8 r[16];
                for (int i = 0; i < 16; ++i) r[i] = block[i * 4];
                stb_compress_bc4_block(dest, r);
                out.insert(out.end(), dest, dest + 8);
            } else {
                u8 rg[32];
                for (int i = 0; i < 16; ++i) {
                    rg[i * 2] = block[i * 4];
                    rg[i * 2 + 1] = block[i * 4 + 1];
                }
                stb_compress_bc5_block(dest, rg);
                out.insert(out.end(), dest, dest + 16);
            }
        }
    }
    return out;
}

int usage() {
    std::fprintf(stderr, "usage: texcook <input> <output.dds> [--format auto|bc1|bc3|bc4|bc5|rgba] [--linear] "
                         "[--max-size N]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        return usage();
    }
    Mode mode = Mode::Auto;
    bool linear = false;
    u32 maxSize = 0;
    for (int i = 3; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--linear") {
            linear = true;
        } else if (a == "--max-size" && i + 1 < argc) {
            maxSize = static_cast<u32>(std::atoi(argv[++i]));
        } else if (a == "--format" && i + 1 < argc) {
            const std::string_view f = argv[++i];
            mode = f == "bc1" ? Mode::BC1 : f == "bc3" ? Mode::BC3 : f == "bc4" ? Mode::BC4
                 : f == "bc5" ? Mode::BC5 : f == "rgba" ? Mode::RGBA : Mode::Auto;
        } else {
            return usage();
        }
    }

    int w = 0, h = 0, n = 0;
    u8* data = stbi_load(argv[1], &w, &h, &n, 4);
    if (!data) {
        std::fprintf(stderr, "texcook: cannot load %s: %s\n", argv[1], stbi_failure_reason());
        return 1;
    }
    const bool srgb = !linear && mode != Mode::BC4 && mode != Mode::BC5;
    Image img;
    img.w = static_cast<u32>(w);
    img.h = static_cast<u32>(h);
    img.px.resize(static_cast<usize>(w) * h * 4);
    bool hasAlpha = false;
    for (usize i = 0; i < img.px.size(); ++i) {
        const float v = data[i] / 255.f;
        const bool color = (i % 4) < 3;
        img.px[i] = (srgb && color) ? srgbToLinear(v) : v;
        hasAlpha |= !color && data[i] < 255;
    }
    stbi_image_free(data);
    if (mode == Mode::Auto) {
        mode = hasAlpha ? Mode::BC3 : Mode::BC1;
    }
    while (maxSize > 0 && std::max(img.w, img.h) > maxSize) {
        img = half(img);
    }

    te::assets::TextureData tex;
    tex.width = img.w;
    tex.height = img.h;
    switch (mode) {
    case Mode::BC1: tex.format = te::rhi::Format::BC1_SRGB; break;
    case Mode::BC3: tex.format = te::rhi::Format::BC3_SRGB; break;
    case Mode::BC4: tex.format = te::rhi::Format::BC4_UNORM; break;
    case Mode::BC5: tex.format = te::rhi::Format::BC5_UNORM; break;
    default: tex.format = srgb ? te::rhi::Format::RGBA8_SRGB : te::rhi::Format::RGBA8_UNORM; break;
    }
    if (linear && (mode == Mode::BC1 || mode == Mode::BC3)) {
        std::fprintf(stderr, "texcook: note: BC1/BC3 are stored as sRGB in this engine\n");
    }
    Image level = img;
    while (true) {
        tex.mips.push_back(encode(level, mode, srgb));
        if (level.w == 1 && level.h == 1) break;
        level = half(level);
    }

    const std::vector<u8> file = te::assets::writeDds(tex);
    std::ofstream out(argv[2], std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    if (!out) {
        std::fprintf(stderr, "texcook: cannot write %s\n", argv[2]);
        return 1;
    }
    std::printf("texcook: %s -> %s  %ux%u, %zu mips, %.1f KB\n", argv[1], argv[2], tex.width, tex.height,
                tex.mips.size(), file.size() / 1024.0);
    return 0;
}
