#pragma once

#include "te/assets/mesh_data.hpp"
#include "te/assets/texture_data.hpp"

namespace te::assets {

struct Ps1Options {
    bool enabled = false;
    float extRatio = 0.15f, extTol = 0.07f;
    float cabRatio = 0.25f, cabTol = 0.015f;
    float intRatio = 0.2f, intTol = 0.03f;
    float keepSize = 3.f;
    int skinSize = 512;
    int texSize = 128;
    int texBig = 256;
    int texColors = 256;
};

// group: kExterior / kInterior / kCab (model785.hpp). Returns false when the part was left as it was.
bool ps1Decimate(MeshData& mesh, unsigned char group, const Ps1Options& o);

// RGBA8 source (mip 0, top row first) -> power-of-two RGBA8 texture with mips; colors 0 = full colour.
[[nodiscard]] TextureData ps1Texture(const std::vector<u8>& rgba, u32 width, u32 height, int maxSide, int colors);

} // namespace te::assets
