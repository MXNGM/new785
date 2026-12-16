#include "tree_impostor.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace game {

namespace {

constexpr te::u32 kCellW = 64, kCellH = 128; // one view

struct View {
    std::vector<te::u8> rgba = std::vector<te::u8>(kCellW * kCellH * 4, 0);
    std::vector<float> depth = std::vector<float>(kCellW * kCellH, -1e30f);
};

void rasterise(const ImpostorSource& src, int axis, float cx, float cz, float width, float height, View& out) {
    const auto& v = src.model->mesh.vertices;
    const auto& idx = src.model->mesh.indices;
    auto project = [&](const te::assets::MeshVertex& p) {
        const float h = axis == 0 ? p.position.x - cx : p.position.z - cz;
        return glm::vec3((h / width + 0.5f) * kCellW, (1.f - p.position.y / height) * kCellH, axis == 0 ? p.position.z : p.position.x);
    };
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        const te::assets::MeshVertex* tri[3] = {&v[idx[t]], &v[idx[t + 1]], &v[idx[t + 2]]};
        const glm::vec3 a = project(*tri[0]), b = project(*tri[1]), c = project(*tri[2]);
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f) continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
        const int x1 = std::min(static_cast<int>(kCellW) - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
        const int y1 = std::min(static_cast<int>(kCellH) - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
                const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
                const float w2 = 1.f - w0 - w1;
                if (w0 < 0.f || w1 < 0.f || w2 < 0.f) continue;
                const float d = w0 * a.z + w1 * b.z + w2 * c.z;
                const std::size_t o = static_cast<std::size_t>(y) * kCellW + static_cast<std::size_t>(x);
                if (d <= out.depth[o]) continue;
                const glm::vec2 uv = w0 * tri[0]->uv + w1 * tri[1]->uv + w2 * tri[2]->uv;
                const auto tx = std::min(src.atlasWidth - 1, static_cast<te::u32>(std::clamp(uv.x, 0.f, 1.f) * static_cast<float>(src.atlasWidth)));
                const auto ty = std::min(src.atlasHeight - 1, static_cast<te::u32>(std::clamp(uv.y, 0.f, 1.f) * static_cast<float>(src.atlasHeight)));
                const te::u8* s = src.atlas->data() + (static_cast<std::size_t>(ty) * src.atlasWidth + tx) * 4;
                if (s[3] < 128) continue;
                out.depth[o] = d;
                std::copy_n(s, 3, out.rgba.data() + o * 4);
                out.rgba[o * 4 + 3] = 255;
            }
        }
    }
    // Bleed colour into transparent texels so filtered mips get no dark fringe.
    for (int pass = 0; pass < 4; ++pass) {
        std::vector<te::u8> next = out.rgba;
        for (te::u32 y = 0; y < kCellH; ++y) {
            for (te::u32 x = 0; x < kCellW; ++x) {
                const std::size_t o = (static_cast<std::size_t>(y) * kCellW + x) * 4;
                if (out.rgba[o + 3] != 0 || (pass > 0 && next[o] + next[o + 1] + next[o + 2] != 0)) continue;
                int sum[3] = {0, 0, 0}, n = 0;
                for (const auto [dx, dy] : std::array<std::pair<int, int>, 4>{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}}) {
                    const int nx = static_cast<int>(x) + dx, ny = static_cast<int>(y) + dy;
                    if (nx < 0 || ny < 0 || nx >= static_cast<int>(kCellW) || ny >= static_cast<int>(kCellH)) continue;
                    const te::u8* q = out.rgba.data() + (static_cast<std::size_t>(ny) * kCellW + static_cast<std::size_t>(nx)) * 4;
                    if (q[0] + q[1] + q[2] == 0) continue;
                    for (int k = 0; k < 3; ++k) sum[k] += q[k];
                    ++n;
                }
                if (n > 0) {
                    for (int k = 0; k < 3; ++k) next[o + static_cast<std::size_t>(k)] = static_cast<te::u8>(sum[k] / n);
                }
            }
        }
        out.rgba = std::move(next);
    }
}

void addQuad(te::assets::MeshData& m, glm::vec3 a, glm::vec3 b, float height, glm::vec2 uv0, glm::vec2 uv1, glm::vec3 facing) {
    for (const float side : {1.f, -1.f}) {
        const glm::vec3 n = glm::normalize(glm::vec3(0.f, 0.8f, 0.f) + facing * (0.45f * side));
        const auto base = static_cast<te::u32>(m.vertices.size());
        m.vertices.push_back({a, n, {uv0.x, uv1.y}});
        m.vertices.push_back({b, n, {uv1.x, uv1.y}});
        m.vertices.push_back({b + glm::vec3(0.f, height, 0.f), n, {uv1.x, uv0.y}});
        m.vertices.push_back({a + glm::vec3(0.f, height, 0.f), n, {uv0.x, uv0.y}});
        if (side > 0.f) m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        else m.indices.insert(m.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }
}

} // namespace

ImpostorBake bakeImpostors(std::span<const ImpostorSource> sources) {
    ImpostorBake out;
    const te::u32 width = kCellW * 2;
    te::u32 height = 1;
    while (height < kCellH * std::max<te::u32>(1, static_cast<te::u32>(sources.size()))) height *= 2;
    std::vector<te::u8> atlas(static_cast<std::size_t>(width) * height * 4, 0);
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const ImpostorSource& src = sources[i];
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const auto& v : src.model->mesh.vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        const float cx = (lo.x + hi.x) * 0.5f, cz = (lo.z + hi.z) * 0.5f;
        const float w = std::max(hi.x - lo.x, hi.z - lo.z) * 1.04f + 0.01f;
        const float h = hi.y * 1.02f + 0.01f;
        te::assets::MeshData mesh;
        for (int axis = 0; axis < 2; ++axis) {
            View view;
            rasterise(src, axis, cx, cz, w, h, view);
            const te::u32 ox = static_cast<te::u32>(axis) * kCellW, oy = static_cast<te::u32>(i) * kCellH;
            for (te::u32 y = 0; y < kCellH; ++y) {
                std::copy_n(view.rgba.data() + static_cast<std::size_t>(y) * kCellW * 4, kCellW * 4,
                            atlas.data() + ((static_cast<std::size_t>(oy) + y) * width + ox) * 4);
            }
            const glm::vec2 uv0((static_cast<float>(ox) + 0.5f) / static_cast<float>(width), (static_cast<float>(oy) + 0.5f) / static_cast<float>(height));
            const glm::vec2 uv1((static_cast<float>(ox + kCellW) - 0.5f) / static_cast<float>(width),
                                (static_cast<float>(oy + kCellH) - 0.5f) / static_cast<float>(height));
            if (axis == 0) addQuad(mesh, {cx - w * 0.5f, 0.f, cz}, {cx + w * 0.5f, 0.f, cz}, h, uv0, uv1, {0.f, 0.f, 1.f});
            else addQuad(mesh, {cx, 0.f, cz - w * 0.5f}, {cx, 0.f, cz + w * 0.5f}, h, uv0, uv1, {1.f, 0.f, 0.f});
        }
        out.meshes.push_back(std::move(mesh));
    }
    out.texture.format = te::rhi::Format::RGBA8_SRGB;
    out.texture.width = width;
    out.texture.height = height;
    out.texture.mips.push_back(std::move(atlas));
    for (te::u32 w = width, h = height; w > 1 || h > 1;) {
        const te::u32 nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
        const std::vector<te::u8>& prev = out.texture.mips.back();
        std::vector<te::u8> next(static_cast<std::size_t>(nw) * nh * 4);
        for (te::u32 y = 0; y < nh; ++y) {
            for (te::u32 x = 0; x < nw; ++x) {
                int sum[4] = {0, 0, 0, 0};
                for (te::u32 k = 0; k < 4; ++k) {
                    const te::u32 sx = std::min(w - 1, x * 2 + (k & 1)), sy = std::min(h - 1, y * 2 + (k >> 1));
                    for (int c = 0; c < 4; ++c) sum[c] += prev[(static_cast<std::size_t>(sy) * w + sx) * 4 + static_cast<std::size_t>(c)];
                }
                te::u8* o = next.data() + (static_cast<std::size_t>(y) * nw + x) * 4;
                for (int c = 0; c < 3; ++c) o[c] = static_cast<te::u8>(sum[c] / 4);
                o[3] = static_cast<te::u8>(std::min(255, sum[3] * 3 / 8)); // keep thin crowns visible in far mips
            }
        }
        out.texture.mips.push_back(std::move(next));
        w = nw;
        h = nh;
    }
    return out;
}

} // namespace game
