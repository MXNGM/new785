#include "te/assets/e3d_import.hpp"

#include "te/assets/ps1.hpp"
#include "te/assets/texture_data.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <atomic>
#include <set>
#include <thread>
#include <tuple>

namespace te::assets {

namespace fs = std::filesystem;

namespace {

struct Sub {
    i32 next = -1, child = -1, type = 0, name = -1, anim = 0, matrix = -1, vertexCount = 0, firstVertex = 0,
        material = 0, indexCount = 0, firstIndex = 0;
    u32 flags = 0;
    glm::vec4 diffuse{1.f};
    float selfIllum = -1.f;
    float minDist2 = 0.f;
    float maxDist2 = 0.f;
    float lodMin = 0.f, lodMax = 0.f; // effective range with the ancestors, metres (0 = none)
    i32 parent = -1;
    i32 anchor = -1;
    bool skip = false;
};

float halfToFloat(u16 h) {
    const u32 sign = (h >> 15) & 1, exp = (h >> 10) & 31, man = h & 1023;
    float v;
    if (exp == 0) v = std::ldexp(static_cast<float>(man), -24);
    else if (exp == 31) v = man ? std::nanf("") : INFINITY;
    else v = std::ldexp(static_cast<float>(man | 1024), static_cast<int>(exp) - 25);
    return sign ? -v : v;
}

float snorm10(u32 v) {
    const int s = (v & 512) ? static_cast<int>(v) - 1024 : static_cast<int>(v);
    return std::max(-1.f, static_cast<float>(s) / 511.f);
}

std::vector<std::string> splitNames(std::span<const u8> blob) {
    std::vector<std::string> out;
    std::string cur;
    for (u8 c : blob) {
        if (c == 0) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c == '\\' ? '/' : static_cast<char>(c));
        }
    }
    return out;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

template <typename T>
T rd(std::span<const u8> b, usize off) {
    T v{};
    if (off + sizeof(T) <= b.size()) std::memcpy(&v, b.data() + off, sizeof(T));
    return v;
}

struct LightInfo {
    i8 light = kNoLight;
    u8 variant = kAlways;
};

LightInfo classify(const std::string& rawName) {
    const std::string n = lower(rawName);
    LightInfo info;
    std::string base = n;
    if (n.size() > 3 && n.compare(n.size() - 3, 3, "_on") == 0) {
        info.variant = kWhenOn;
        base = n.substr(0, n.size() - 3);
    } else if (n.size() > 4 && n.compare(n.size() - 4, 4, "_off") == 0) {
        info.variant = kWhenOff;
        base = n.substr(0, n.size() - 4);
    }
    auto code = [&](const char* prefix, int offset) {
        const usize len = std::strlen(prefix);
        if (base.size() == len + 2 && base.compare(0, len, prefix) == 0) {
            const int e = base[len] - '0', p = base[len + 1] - '0';
            if (e >= 1 && e <= 2 && p >= 1 && p <= 3) info.light = static_cast<i8>(offset + (e - 1) * 3 + (p - 1));
        }
    };
    code("headlamp", 0);
    code("endsignal", 6);
    return info;
}

std::string safeName(std::string s) {
    for (char& c : s) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    }
    return s;
}

} // namespace

Result<Model785> convertE3d(std::span<const u8> data, const E3dTextureResolver& resolve, u8 group, const E3dControls* controlsIn,
                            const std::string& wheelPrefix) {
    if (data.size() < 8 || std::memcmp(data.data(), "E3D0", 4) != 0) return Error{"not an E3D file"};
    const usize end = std::min<usize>(data.size(), rd<u32>(data, 4));
    std::map<std::string, std::span<const u8>> chunks;
    for (usize o = 8; o + 8 <= end;) {
        const std::string id(reinterpret_cast<const char*>(data.data() + o), 4);
        const u32 n = rd<u32>(data, o + 4);
        if (n < 8 || o + n > end) return Error{"E3D: bad chunk " + id};
        chunks.emplace(id, data.subspan(o + 8, n - 8));
        o += n;
    }
    auto find = [&](const char* prefix) -> std::pair<std::string, std::span<const u8>> {
        for (const auto& [k, v] : chunks) {
            if (k.compare(0, 3, prefix) == 0) return {k, v};
        }
        return {};
    };
    const auto [subId, subBlob] = find("SUB");
    if (subId.empty()) return Error{"E3D: no SUB chunk"};
    const usize rec = 256 + 64 * static_cast<usize>(subId[3] - '0');
    const std::vector<std::string> names = chunks.contains("NAM0") ? splitNames(chunks["NAM0"]) : std::vector<std::string>{};
    const std::vector<std::string> textures = chunks.contains("TEX0") ? splitNames(chunks["TEX0"]) : std::vector<std::string>{};

    std::vector<glm::mat4> matrices;
    if (chunks.contains("TRA0")) {
        const auto b = chunks["TRA0"];
        for (usize i = 0; i + 64 <= b.size(); i += 64) {
            glm::mat4 m;
            std::memcpy(glm::value_ptr(m), b.data() + i, 64);
            matrices.push_back(m);
        }
    } else if (chunks.contains("TRA1")) {
        const auto b = chunks["TRA1"];
        for (usize i = 0; i + 128 <= b.size(); i += 128) {
            glm::mat4 m;
            for (int k = 0; k < 16; ++k) glm::value_ptr(m)[k] = static_cast<float>(rd<double>(b, i + k * 8));
            matrices.push_back(m);
        }
    }

    std::vector<MeshVertex> verts;
    if (const auto [id, b] = find("VNT"); !id.empty()) {
        const int kind = id[3] - '0';
        const int base = kind % 4 == 0 ? 32 : kind % 4 == 1 ? 20 : kind % 4 == 2 ? 48 : 0;
        if (base == 0 || kind > 6) return Error{"E3D: unsupported vertex chunk " + id};
        const usize stride = static_cast<usize>(base) + (kind < 4 ? 0 : kind == 5 ? 8 : 16);
        for (usize i = 0; i + stride <= b.size(); i += stride) {
            MeshVertex v;
            if (kind % 4 == 1) {
                v.position = {halfToFloat(rd<u16>(b, i)), halfToFloat(rd<u16>(b, i + 2)), halfToFloat(rd<u16>(b, i + 4))};
                const u32 n = rd<u32>(b, i + 8);
                v.normal = {snorm10(n & 1023), snorm10((n >> 10) & 1023), snorm10((n >> 20) & 1023)};
                v.uv = {halfToFloat(rd<u16>(b, i + 12)), halfToFloat(rd<u16>(b, i + 14))};
            } else {
                v.position = {rd<float>(b, i), rd<float>(b, i + 4), rd<float>(b, i + 8)};
                v.normal = {rd<float>(b, i + 12), rd<float>(b, i + 16), rd<float>(b, i + 20)};
                v.uv = {rd<float>(b, i + 24), rd<float>(b, i + 28)};
            }
            verts.push_back(v);
        }
    }
    std::vector<u32> indices;
    bool indexed = false;
    if (const auto [id, b] = find("IDX"); !id.empty()) {
        indexed = true;
        const usize size = static_cast<usize>(id[3] - '0');
        if (size != 1 && size != 2 && size != 4) return Error{"E3D: unsupported index chunk " + id};
        for (usize i = 0; i + size <= b.size(); i += size) {
            indices.push_back(size == 1 ? rd<u8>(b, i) : size == 2 ? rd<u16>(b, i) : rd<u32>(b, i));
        }
    }

    std::vector<Sub> subs(subBlob.size() / rec);
    for (usize i = 0; i < subs.size(); ++i) {
        const usize o = i * rec;
        Sub& s = subs[i];
        s.next = rd<i32>(subBlob, o);
        s.child = rd<i32>(subBlob, o + 4);
        s.type = rd<i32>(subBlob, o + 8);
        s.name = rd<i32>(subBlob, o + 12);
        s.anim = rd<i32>(subBlob, o + 16);
        s.flags = rd<u32>(subBlob, o + 20);
        s.matrix = rd<i32>(subBlob, o + 24);
        s.vertexCount = rd<i32>(subBlob, o + 28);
        s.firstVertex = rd<i32>(subBlob, o + 32);
        s.material = rd<i32>(subBlob, o + 36);
        s.selfIllum = rd<float>(subBlob, o + 44);
        s.minDist2 = rd<float>(subBlob, o + 120);
        s.maxDist2 = rd<float>(subBlob, o + 116);
        for (int c = 0; c < 4; ++c) s.diffuse[c] = rd<float>(subBlob, o + 64 + c * 4);
        s.indexCount = rd<i32>(subBlob, o + 156);
        s.firstIndex = rd<i32>(subBlob, o + 160);
    }
    if (subs.empty()) return Error{"E3D: no submodels"};

    E3dControls localControls = controlsIn ? *controlsIn : E3dControls{};
    if (group == kExterior) {
        for (const std::string& n : names) {
            const std::string l = lower(n);
            if (l == "bogie1" || l == "bogie2") localControls[l] = {l == "bogie1" ? kCtlBogie1 : kCtlBogie2, kMotionRotate, 1.f / 6.2831853f, 0.f, 1};
            if (l == "coupler1_on" || l == "coupler2_on") localControls[l] = {l[7] == '1' ? kCtlCoupler1 : kCtlCoupler2, kMotionVisible};
            if (l == "coupler1_off" || l == "coupler2_off") localControls[l] = {l[7] == '1' ? kCtlCoupler1 : kCtlCoupler2, kMotionHidden};
        }
    }
    if (!wheelPrefix.empty()) {
        for (const std::string& n : names) {
            if (lower(n).starts_with(lower(wheelPrefix))) localControls[lower(n)] = {kCtlWheel, kMotionRotate, 0.f, 0.f, 0};
        }
    }
    const E3dControls* controls = localControls.empty() ? nullptr : &localControls;
    std::vector<glm::mat4> world(subs.size(), glm::mat4(1.f));
    std::vector<u8> seen(subs.size(), 0);
    std::vector<i32> order;
    auto walk = [&](auto&& self, i32 i, i32 parent) -> void {
        while (i >= 0 && static_cast<usize>(i) < subs.size() && !seen[static_cast<usize>(i)]) {
            Sub& s = subs[static_cast<usize>(i)];
            seen[static_cast<usize>(i)] = 1;
            s.parent = parent;
            const std::string nm = s.name >= 0 && static_cast<usize>(s.name) < names.size() ? lower(names[static_cast<usize>(s.name)]) : "";
            const bool figure = s.material > 0 && static_cast<usize>(s.material) < textures.size() &&
                                lower(textures[static_cast<usize>(s.material)]).find("posers/") != std::string::npos;
            s.skip = (parent >= 0 && subs[static_cast<usize>(parent)].skip) || nm == "cien" || figure;
            const float own = s.maxDist2 > 0.f && s.maxDist2 < 999.f * 999.f ? std::sqrt(s.maxDist2) : 0.f;
            const float parentMin = parent >= 0 ? subs[static_cast<usize>(parent)].lodMin : 0.f;
            const float parentMax = parent >= 0 ? subs[static_cast<usize>(parent)].lodMax : 0.f;
            s.lodMin = std::max(parentMin, s.minDist2 > 0.f ? std::sqrt(s.minDist2) : 0.f);
            s.lodMax = parentMax == 0.f ? own : (own == 0.f ? parentMax : std::min(parentMax, own));
            s.anchor = controls && controls->contains(nm) ? i : (parent >= 0 ? subs[static_cast<usize>(parent)].anchor : -1);
            const glm::mat4 local = s.matrix >= 0 && static_cast<usize>(s.matrix) < matrices.size()
                                        ? matrices[static_cast<usize>(s.matrix)]
                                        : glm::mat4(1.f);
            world[static_cast<usize>(i)] = (parent >= 0 ? world[static_cast<usize>(parent)] : glm::mat4(1.f)) * local;
            order.push_back(i);
            self(self, s.child, i);
            i = s.next;
        }
    };
    walk(walk, 0, -1);

    Model785 model;
    if (group == kExterior) {
        for (const i32 si : order) {
            const Sub& s = subs[static_cast<usize>(si)];
            const std::string nm = s.name >= 0 && static_cast<usize>(s.name) < names.size() ? lower(names[static_cast<usize>(s.name)]) : "";
            if (nm.starts_with("smokesource") && model.smoke.size() < 8) model.smoke.emplace_back(world[static_cast<usize>(si)][3]);
        }
    }
    std::map<std::pair<i32, int>, u32> materialIds;
    std::map<std::tuple<u32, i8, u8, i32, int, int>, u32> partIds;
    glm::vec3 bmin(1e9f), bmax(-1e9f);

    auto materialFor = [&](const Sub& s, bool emissive, bool red) -> u32 {
        const auto key = std::make_pair(s.material, static_cast<int>(emissive) + (red ? 2 : 0));
        if (const auto it = materialIds.find(key); it != materialIds.end()) return it->second;
        Model785Material m;
        m.emissive = emissive;
        if (s.material < 0) {
            m.name = "skin";
            m.skin = true;
            m.skinSlot = static_cast<u8>(std::clamp(-s.material, 1, 4));
        } else if (s.material > 0 && static_cast<usize>(s.material) < textures.size() && lower(textures[static_cast<usize>(s.material)]) != "colored") {
            m.name = textures[static_cast<usize>(s.material)];
            m.texture = resolve ? resolve(m.name) : std::string{};
        } else {
            m.name = "colored";
        }
        if (m.texture.empty() && !m.skin) m.color = {s.diffuse.r, s.diffuse.g, s.diffuse.b, 1.f};
        if (red) m.color = {1.f, 0.12f, 0.08f, 1.f};
        const u32 id = static_cast<u32>(model.materials.size());
        model.materials.push_back(std::move(m));
        materialIds[key] = id;
        return id;
    };

    for (const i32 si : order) {
        const Sub& s = subs[static_cast<usize>(si)];
        if (s.skip || s.type != 4 || s.vertexCount <= 0 || s.firstVertex < 0 ||
            static_cast<usize>(s.firstVertex) + static_cast<usize>(s.vertexCount) > verts.size()) {
            continue;
        }
        const std::string name = s.name >= 0 && static_cast<usize>(s.name) < names.size() ? names[static_cast<usize>(s.name)] : "";
        const LightInfo li = classify(name);
        const bool emissive = li.light != kNoLight && li.variant == kWhenOn;
        const glm::mat4& w = world[static_cast<usize>(si)];
        const glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(w)));
        const bool mirrored = glm::determinant(glm::mat3(w)) < 0.f;
        const u32 mat = materialFor(s, emissive, emissive && li.light >= 6);
        const auto pk = std::make_tuple(mat, li.light, li.variant, s.anchor, static_cast<int>(s.lodMin * 10.f), static_cast<int>(s.lodMax * 10.f));
        auto it = partIds.find(pk);
        if (it == partIds.end()) {
            Model785Part p;
            p.name = li.light != kNoLight || li.variant != kAlways ? lower(name) : "body";
            if (s.anchor >= 0) {
                const Sub& a = subs[static_cast<usize>(s.anchor)];
                const std::string an = a.name >= 0 && static_cast<usize>(a.name) < names.size() ? lower(names[static_cast<usize>(a.name)]) : "";
                const E3dControl& c = controls->at(an);
                const glm::mat4& aw = world[static_cast<usize>(s.anchor)];
                p.name = an;
                p.control = c.control;
                p.motion = c.motion;
                p.scale = c.scale;
                p.offset = c.offset;
                const glm::vec3 axis(c.motion == kMotionMove ? aw[2] : aw[std::min<int>(c.axis, 2)]);
                p.axis = glm::length(axis) > 1e-6f ? glm::normalize(axis) : glm::vec3(0.f, 1.f, 0.f);
                p.pivot = glm::vec3(aw[3]);
            }
            p.material = mat;
            p.light = li.light;
            p.variant = li.variant;
            p.group = group;
            p.minDistance = s.lodMin;
            p.maxDistance = s.lodMax;
            it = partIds.emplace(pk, static_cast<u32>(model.parts.size())).first;
            model.parts.push_back(std::move(p));
        }
        MeshData& mesh = model.parts[it->second].mesh;
        const u32 baseIndex = static_cast<u32>(mesh.vertices.size());
        for (i32 k = 0; k < s.vertexCount; ++k) {
            MeshVertex v = verts[static_cast<usize>(s.firstVertex + k)];
            v.position = glm::vec3(w * glm::vec4(v.position, 1.f));
            v.normal = glm::normalize(nm * v.normal);
            bmin = glm::min(bmin, v.position);
            bmax = glm::max(bmax, v.position);
            mesh.vertices.push_back(v);
        }
        auto addTri = [&](u32 a, u32 b, u32 c) {
            if (a >= static_cast<u32>(s.vertexCount) || b >= static_cast<u32>(s.vertexCount) || c >= static_cast<u32>(s.vertexCount)) return;
            if (mirrored) std::swap(b, c);
            mesh.indices.push_back(baseIndex + a);
            mesh.indices.push_back(baseIndex + b);
            mesh.indices.push_back(baseIndex + c);
        };
        if (indexed && s.indexCount > 0) {
            if (s.firstIndex < 0 || static_cast<usize>(s.firstIndex) + static_cast<usize>(s.indexCount) > indices.size()) continue;
            for (i32 k = 0; k + 2 < s.indexCount; k += 3) {
                addTri(indices[static_cast<usize>(s.firstIndex + k)], indices[static_cast<usize>(s.firstIndex + k + 1)],
                       indices[static_cast<usize>(s.firstIndex + k + 2)]);
            }
        } else {
            for (i32 k = 0; k + 2 < s.vertexCount; k += 3) addTri(static_cast<u32>(k), static_cast<u32>(k + 1), static_cast<u32>(k + 2));
        }
    }
    std::erase_if(model.parts, [](const Model785Part& p) { return p.mesh.indices.empty(); });
    if (model.parts.empty()) return Error{"E3D: no triangle geometry"};
    for (Model785Part& p : model.parts) {
        if (p.control != kCtlWheel) continue;
        float lo = 1e9f, hi = -1e9f;
        for (const MeshVertex& v : p.mesh.vertices) {
            lo = std::min(lo, v.position.y);
            hi = std::max(hi, v.position.y);
        }
        const float radius = std::max(0.05f, (hi - lo) * 0.5f);
        p.scale = 1.f / (6.2831853f * radius); // turns per metre rolled
    }
    // Lamp bits from the geometry: per end and kind, the highest headlamp is the top one, the others left / right
    // as seen looking out of that end (names differ between models).
    std::map<i8, glm::vec3> centre;
    std::map<i8, int> count;
    for (const Model785Part& p : model.parts) {
        if (p.light == kNoLight) continue;
        glm::vec3 sum(0.f);
        for (const MeshVertex& v : p.mesh.vertices) sum += v.position;
        centre[p.light] += sum / static_cast<float>(std::max<usize>(1, p.mesh.vertices.size()));
        ++count[p.light];
    }
    for (auto& [code, c] : centre) c /= static_cast<float>(count[code]);
    std::map<i8, i8> remap;
    for (int kind = 0; kind < 2; ++kind) {
        for (int e = 0; e < 2; ++e) {
            std::vector<std::pair<i8, glm::vec3>> lamps;
            for (int pos = 0; pos < 3; ++pos) {
                const auto code = static_cast<i8>(kind * 6 + e * 3 + pos);
                if (const auto f = centre.find(code); f != centre.end()) lamps.emplace_back(code, f->second);
            }
            if (lamps.empty()) continue;
            float meanZ = 0.f, top = -1e9f, low = 1e9f;
            for (const auto& [code, c] : lamps) {
                meanZ += c.z / static_cast<float>(lamps.size());
                top = std::max(top, c.y);
                low = std::min(low, c.y);
            }
            const float leftSign = meanZ >= 0.f ? 1.f : -1.f; // looking along +Z, +X is on the left
            const auto endIndex = meanZ >= 0.f ? 0 : 1;
            for (const auto& [code, c] : lamps) {
                int slot = c.x * leftSign > 0.f ? 0 : 1;
                if (kind == 0 && lamps.size() > 2 && c.y == top && top - low > 0.3f) slot = 2;
                remap[code] = static_cast<i8>(kind * 6 + endIndex * 3 + slot);
            }
        }
    }
    for (Model785Part& p : model.parts) {
        if (const auto f = remap.find(p.light); f != remap.end()) p.light = f->second;
    }
    model.boundsMin = bmin;
    model.boundsMax = bmax;
    return model;
}


namespace {

std::string parseMat(const fs::path& path) {
    std::ifstream in(path);
    if (!in) return {};
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string spaced;
    for (char c : text) {
        if (c == '{' || c == '}') {
            spaced += ' ';
            spaced += c;
            spaced += ' ';
        } else {
            spaced += c;
        }
    }
    std::vector<std::string> tokens;
    std::string cur;
    for (char c : spaced + " ") {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!cur.empty()) tokens.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    int depth = 0;
    for (usize i = 0; i < tokens.size(); ++i) {
        if (tokens[i] == "{") ++depth;
        else if (tokens[i] == "}") depth = std::max(0, depth - 1);
        else if (depth == 0 && i + 1 < tokens.size()) {
            const std::string k = lower(tokens[i]);
            if (k == "texture1:" || k == "texture_diffuse:") {
                std::string v = tokens[i + 1];
                std::replace(v.begin(), v.end(), '\\', '/');
                return v;
            }
        }
    }
    return {};
}

fs::path tryDds(const fs::path& base) {
    std::error_code ec;
    if (lower(base.extension().string()) == ".dds" && fs::is_regular_file(base, ec)) return base;
    fs::path p = base;
    p += ".dds";
    if (fs::is_regular_file(p, ec)) return p;
    return {};
}

fs::path findRoot(const fs::path& e3dFile) {
    std::error_code ec;
    fs::path d = fs::absolute(e3dFile, ec).parent_path();
    while (!d.empty()) {
        if (fs::is_directory(d / "textures", ec) && fs::is_directory(d / "dynamic", ec)) return d;
        if (d == d.parent_path()) break;
        d = d.parent_path();
    }
    return {};
}

fs::path resolveSource(const std::string& rawName, const fs::path& modelDir, const fs::path& root) {
    std::string name = rawName;
    std::replace(name.begin(), name.end(), '\\', '/');
    while (!name.empty() && name.front() == '/') name.erase(name.begin());
    if (name.empty() || lower(name) == "colored") return {};
    std::vector<fs::path> bases{modelDir / name};
    if (!root.empty()) {
        bases.push_back(root / "textures" / name);
        bases.push_back(root / name);
    }
    for (const fs::path& base : bases) {
        fs::path mat = base;
        mat += ".mat";
        std::error_code ec;
        if (fs::is_regular_file(mat, ec)) {
            const std::string ref = parseMat(mat);
            if (!ref.empty()) {
                fs::path refStem = ref;
                if (refStem.has_extension()) refStem.replace_extension();
                for (const fs::path& cand : {mat.parent_path() / refStem, root.empty() ? fs::path{} : root / refStem,
                                            root.empty() ? fs::path{} : root / "textures" / refStem, modelDir / refStem}) {
                    if (cand.empty()) continue;
                    if (const fs::path f = tryDds(cand); !f.empty()) return f;
                }
            }
        }
        if (const fs::path f = tryDds(base); !f.empty()) return f;
    }
    return {};
}

std::mutex g_convertedMutex;
std::map<std::string, std::string> g_converted;
std::map<std::string, std::shared_ptr<std::mutex>> g_fileLocks;

bool copyDds(const fs::path& from, const fs::path& to, bool decode, const Ps1Options* ps1 = nullptr, bool skin = false) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    if (decode) {
        std::shared_ptr<std::mutex> fileLock;
        {
            const std::lock_guard lock(g_convertedMutex);
            auto& slot = g_fileLocks[to.string()];
            if (!slot) slot = std::make_shared<std::mutex>();
            fileLock = slot;
        }
        const std::lock_guard fileGuard(*fileLock);
        {
            const std::lock_guard lock(g_convertedMutex);
            const auto it = g_converted.find(to.string());
            if (it != g_converted.end() && it->second == from.string()) {
                const auto outTime = fs::last_write_time(to, ec);
                if (!ec && outTime >= fs::last_write_time(from, ec) && !ec && fs::file_size(to, ec) > 0) return true;
            }
        }
        auto tex = loadDds(from);
        if (!tex) return false;
        if (ps1 && ps1->enabled) {
            const int side = skin ? ps1->skinSize : std::max(tex.value().width, tex.value().height) >= 1024 ? ps1->texBig : ps1->texSize;
            usize level = 0;
            while (level + 1 < tex.value().mips.size() && (tex.value().width >> (level + 1)) >= static_cast<u32>(side) * 2 &&
                   (tex.value().height >> (level + 1)) >= 4)
                ++level;
            if (level > 0) {
                TextureData sub;
                sub.format = tex.value().format;
                sub.width = std::max(1u, tex.value().width >> level);
                sub.height = std::max(1u, tex.value().height >> level);
                sub.mips.push_back(std::move(tex.value().mips[level]));
                tex = std::move(sub);
            }
            auto rgba = decodeRgba8(tex.value());
            if (rgba) {
                tex = ps1Texture(rgba.value(), tex.value().width, tex.value().height, side, skin ? 0 : ps1->texColors);
            }
        }
        const std::vector<u8> bytes = writeDds(tex.value());
        fs::path tmp = to;
        tmp += "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + ".part";
        {
            std::ofstream out(tmp, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out.good()) return false;
        }
        fs::rename(tmp, to, ec);
        if (ec) {
            std::error_code ec2;
            fs::remove(tmp, ec2);
            if (!fs::exists(to, ec2) || fs::file_size(to, ec2) == 0) return false;
        }
        const std::lock_guard lock(g_convertedMutex);
        g_converted[to.string()] = from.string();
        return true;
    }
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

} // namespace

namespace {

// Sound files named in the .mmd and the .inc files next to it, copied to outDir/sounds (the source is only read).
int copySounds(const fs::path& mmd, const fs::path& root, const fs::path& outDir, std::set<std::string>& missing) {
    const fs::path srcDir = mmd.parent_path();
    std::vector<fs::path> texts;
    std::error_code ec;
    if (fs::is_regular_file(mmd, ec)) texts.push_back(mmd);
    for (const auto& e : fs::directory_iterator(srcDir, ec)) {
        if (e.is_regular_file() && lower(e.path().extension().string()) == ".inc") texts.push_back(e.path());
    }
    std::set<std::string> names;
    for (const fs::path& t : texts) {
        std::ifstream in(t, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (lower(text).find("radiocall3_sw") != std::string::npos) names.insert("24150_koliber_zew3.wav"); // the radio call 3 tone (the simulation data names it, not the .mmd)
        std::string cur, prev;
        bool set = false;
        auto flush = [&] {
            while (!cur.empty() && cur.back() == ',') cur.pop_back();
            const std::string l = lower(cur);
            if (l == "soundset:") set = true;
            else if (l == "]") set = false;
            const bool soundKey = (set || (prev.starts_with("sound") && prev.ends_with(":") && prev != "sounds:")) && !l.empty() && l.find('.') == std::string::npos &&
                                  l != "[" && l != "]" && !l.starts_with("!") && !l.ends_with(":") && std::any_of(l.begin(), l.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; });
            if ((l.size() > 4 && (l.ends_with(".wav") || l.ends_with(".ogg"))) || soundKey) {
                std::string n = soundKey ? cur + ".wav" : cur;
                std::replace(n.begin(), n.end(), '\\', '/');
                names.insert(n);
            }
            if (!cur.empty()) prev = l;
            cur.clear();
        };
        for (char c : text) {
            if (std::isspace(static_cast<unsigned char>(c)) || c == '{' || c == '}' || c == '"' || c == ',' || c == '|') flush();
            else cur += c;
        }
        flush();
    }
    // MaSzyna looks a sound up by name with any extension (.wav in the .mmd, .ogg on disk), so index by stem.
    std::map<std::string, fs::path> index;
    auto indexDir = [&](const fs::path& dir) {
        if (dir.empty()) return;
        for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file()) continue;
            const std::string ext = lower(it->path().extension().string());
            if (ext == ".wav" || ext == ".ogg") index.emplace(lower(it->path().stem().string()), it->path());
        }
    };
    indexDir(srcDir);
    if (!root.empty()) indexDir(root / "sounds");
    int copied = 0;
    for (const std::string& n : names) {
        const auto found = index.find(lower(fs::path(n).stem().string()));
        if (found == index.end()) {
            missing.insert("sound " + n);
            continue;
        }
        fs::create_directories(outDir / "sounds", ec);
        fs::copy_file(found->second, outDir / "sounds" / found->second.filename(), fs::copy_options::overwrite_existing, ec);
        if (!ec) ++copied;
    }
    return copied;
}

// Tokens of an .mmd with `include file p1 p2 ... end` expanded, "(pN)" replaced by the parameters
// (comments dropped, braces as tokens). Included files are relative to the vehicle folder.
void mmdTokens(const fs::path& file, std::vector<std::string>& out, int depth, const std::vector<std::string>& params = {}) {
    std::ifstream in(file, std::ios::binary);
    if (!in || depth > 4) return;
    std::string line, tok;
    std::vector<std::string> toks;
    while (std::getline(in, line)) {
        if (toks.empty() && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
        if (const auto c = line.find("//"); c != std::string::npos) line.resize(c);
        const std::string l = line + " ";
        for (usize k = 0; k < l.size(); ++k) {
            const char ch = l[k];
            bool name = false;
            if (ch == ']') {
                name = !tok.empty() && k + 1 < l.size() && !std::isspace(static_cast<unsigned char>(l[k + 1])) && l[k + 1] != '}' && l[k + 1] != ']';
            } else if (ch == '[' && tok.empty()) {
                usize e = k + 1;
                while (e < l.size() && !std::isspace(static_cast<unsigned char>(l[e]))) ++e;
                const usize close = l.find(']', k + 1);
                name = close != std::string::npos && close + 1 < e;
            }
            if (!name && (std::isspace(static_cast<unsigned char>(ch)) || ch == '{' || ch == '}' || ch == '[' || ch == ']')) {
                if (!tok.empty()) toks.push_back(std::move(tok));
                tok.clear();
                if (ch == '{' || ch == '}' || ch == '[' || ch == ']') toks.emplace_back(1, ch);
            } else {
                tok += ch;
            }
        }
    }
    for (std::string& t : toks) {
        for (usize p = 0; p < params.size(); ++p) {
            const std::string key = "(p" + std::to_string(p + 1) + ")";
            for (usize at = t.find(key); at != std::string::npos; at = t.find(key, at + params[p].size())) t.replace(at, key.size(), params[p]);
        }
    }
    for (usize i = 0; i < toks.size(); ++i) {
        if (lower(toks[i]) != "include") {
            out.push_back(toks[i]);
            continue;
        }
        usize j = i + 1;
        const bool list = j < toks.size() && toks[j] == "[";
        if (list) ++j;
        for (; j < toks.size() && toks[j] != "]" && lower(toks[j]) != "end"; ++j) {
            if (list) {
                mmdTokens(file.parent_path() / toks[j], out, depth + 1);
                continue;
            }
            const fs::path inc = file.parent_path() / toks[j];
            std::vector<std::string> sub;
            for (++j; j < toks.size() && lower(toks[j]) != "end"; ++j) sub.push_back(toks[j]);
            mmdTokens(inc, out, depth + 1, sub);
            break;
        }
        while (j < toks.size() && lower(toks[j]) != "end") ++j;
        i = j;
    }
}

const std::map<std::string, u8>& cabControlKeys() {
    static const std::map<std::string, u8> k{
        {"jointctrl", kCtlThrottle}, {"mainctrl", kCtlThrottle}, {"brakectrl", kCtlBrakeValve}, {"localbrake", kCtlIndependent},
        {"dirkey", kCtlReverser}, {"tachometer", kCtlSpeed}, {"brakepress", kCtlBrakeCylinder}, {"pipepress", kCtlBrakePipe},
        {"compressor", kCtlMainReservoir}, {"compressorb", kCtlMainReservoir}, {"enrot1m", kCtlEngineRevs}, {"enrot2m", kCtlEngineRevs},
        {"oilpress", kCtlOilPressure}, {"horn_bt", kCtlHorn}, {"releaser_bt", kCtlReleaser}, {"fuelpump_sw", kCtlFuelPump},
        {"oilpump_sw", kCtlOilPump}, {"instrumentlight_sw", kCtlInstrumentLight}, {"cablight_sw", kCtlCabLight},
        {"i-instrumentlight", kCtlInstrumentLight}, {"i-motor_ovld", kCtlMotorOverload}, {"i-security_aware", kCtlVigilanceWarn},
        {"i-security_cabsignal", kCtlCabSignal}, {"main_on_bt", kCtlStarter}, {"main_off_bt", kCtlStop},
        {"security_reset_bt", kCtlVigilanceReset}, {"battery_sw", kCtlBattery}, {"sand_bt", kCtlSand},
        {"leftlight_sw", kCtlLamp + 0}, {"rightlight_sw", kCtlLamp + 1}, {"upperlight_sw", kCtlLamp + 2},
        {"rearleftlight_sw", kCtlLamp + 3}, {"rearrightlight_sw", kCtlLamp + 4}, {"rearupperlight_sw", kCtlLamp + 5},
        {"leftend_sw", kCtlLamp + 6}, {"rightend_sw", kCtlLamp + 7}, {"rearleftend_sw", kCtlLamp + 9}, {"rearrightend_sw", kCtlLamp + 10}};
    return k;
}

E3dControls cabControls(const fs::path& mmd, std::vector<Model785CabControl>& generic, std::set<std::string>& missing);

// model/sounds.txt for the game (game/src/loco_sound.hpp) from the .mmd sound blocks; files as copied to sounds/.
int writeSoundList(const fs::path& mmd, const fs::path& outDir) {
    std::vector<std::string> t;
    mmdTokens(mmd, t, 0);
    std::map<std::string, std::string> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(outDir / "sounds", ec)) files.emplace(lower(e.path().stem().string()), e.path().filename().string());
    auto file = [&](std::string name) -> std::string {
        if (const auto p = name.find('|'); p != std::string::npos) name.resize(p);
        while (!name.empty() && name.back() == ',') name.pop_back();
        std::replace(name.begin(), name.end(), '\\', '/');
        if (name.empty() || name[0] == '!') return {};
        const std::string stem = lower(fs::path(name).stem().string());
        if (stem.starts_with("silence")) return {};
        if (const auto it = files.find(stem); it != files.end()) return it->second;
        if (const auto b = stem.find(']'); b != std::string::npos) {
            if (const auto it = files.find(stem.substr(b + 1)); it != files.end()) return it->second;
        }
        return {};
    };
    auto dash = [](const std::string& f) { return f.empty() ? std::string("-") : f; };
    std::string out = "# 785 loco sounds from " + mmd.filename().string() + " (written by the E3D import)\n";
    int lines = 0;
    auto emit = [&](const std::string& l) {
        out += l + '\n';
        ++lines;
    };
    auto numbered = [&](const std::map<std::string, std::string>& kv, const std::string& kind, bool keepSilence) {
        for (const auto& [k, v] : kv) {
            if (k.size() <= 5 || !k.starts_with("sound")) continue;
            const std::string n = k.substr(5);
            if (!std::isdigit(static_cast<unsigned char>(n[0])) && !(n[0] == '-' && n.size() > 1)) continue;
            const std::string f = file(v);
            if (!f.empty()) emit(kind + " " + n + " " + f);
            else if (keepSilence) emit(kind + " " + n + " -");
        }
    };
    std::map<std::string, u8> ctlKeys = cabControlKeys();
    {
        std::vector<Model785CabControl> generic;
        std::set<std::string> unused;
        (void)cabControls(mmd, generic, unused);
        for (usize g = 0; g < generic.size(); ++g) ctlKeys.emplace(generic[g].name, static_cast<u8>(kCtlGeneric + g));
    }
    std::map<std::string, std::string> hornLines;
    std::set<std::string> done;
    for (usize i = 0; i + 1 < t.size(); ++i) {
        const std::string key = lower(t[i]);
        if (key.empty() || key.back() != ':') continue;
        const std::string name = key.substr(0, key.size() - 1);
        if (done.contains(name)) continue;
        std::map<std::string, std::string> kv;
        std::vector<std::string> list;
        if (t[i + 1] == "{") {
            usize j = i + 2;
            for (; j + 1 < t.size() && t[j] != "}"; ++j) {
                if (t[j].empty() || t[j].back() != ':') continue;
                const std::string k = lower(t[j].substr(0, t[j].size() - 1));
                if (t[j + 1] == "[") {
                    usize m = j + 2;
                    for (; m < t.size() && t[m] != "]"; ++m) {
                        if (k == "soundset" || k == "soundmain") list.push_back(t[m]);
                    }
                    if (m > j + 2) kv[k] = t[j + 2];
                    j = m;
                } else {
                    kv[k] = t[j + 1];
                }
            }
        } else {
            kv["soundmain"] = t[i + 1];
        }
        bool ctlSounds = false;
        for (const auto& [k, v] : kv) {
            if (k.size() > 5 && k.starts_with("sound") && (k == "soundinc" || k == "sounddec" || std::isdigit(static_cast<unsigned char>(k[5])) || k[5] == '-')) ctlSounds = true;
        }
        bool used = true;
        if (const auto ck = ctlKeys.find(name); ck != ctlKeys.end() && !name.starts_with("i-") && t[i + 1] == "{" && ctlSounds) {
            const std::string inc = file(kv["soundinc"]), dec = file(kv["sounddec"]);
            const std::string id = std::to_string(ck->second);
            if (!inc.empty() || !dec.empty()) emit("ctl " + id + " " + dash(inc) + " " + dash(dec));
            for (const auto& [k, v] : kv) {
                if (k.size() <= 5 || !k.starts_with("sound")) continue;
                const std::string n = k.substr(5);
                if (!std::isdigit(static_cast<unsigned char>(n[0])) && !(n[0] == '-' && n.size() > 1)) continue;
                if (const std::string f = file(v); !f.empty()) emit("ctlpos " + id + " " + n + " " + f);
            }
            used = !inc.empty() || !dec.empty();
        } else if (name == "engine") {
            numbered(kv, "engine", false);
            if (const std::string f = file(kv["soundend"]); !f.empty()) emit("engine_stop " + f);
        } else if (name == "brakesound") {
            numbered(kv, "brake", false);
        } else if (name == "brake") {
            if (kv.contains("soundmain")) {
                if (const std::string f = file(kv["soundmain"]); !f.empty()) emit("squeal 0 " + f);
            } else {
                numbered(kv, "squeal", true);
            }
        } else if (name == "tachoclock") {
            numbered(kv, "tacho", false);
        } else if (name == "tachometer") {
            for (usize k = i + 1; k + 3 < t.size() && k < i + 16; ++k) {
                if (lower(t[k]) != "soundinc:") continue;
                const std::string f = t[k + 1] == "{" ? file(t[k + 3]) : file(t[k + 1]);
                if (!f.empty()) emit("tick " + f);
                break;
            }
        } else if (name == "horn1" || name == "horn2") {
            std::string a = file(kv["soundbegin"]), b = file(kv["soundmain"]), c = file(kv["soundend"]);
            if (b.empty()) {
                std::vector<std::string> sets{""};
                for (const std::string& s : list) {
                    std::string x = s;
                    const bool next = x.ends_with(",");
                    if (next) x.pop_back();
                    sets.back() += x;
                    if (next) sets.emplace_back();
                }
                for (const std::string& set : sets) {
                    std::vector<std::string> p;
                    std::string cur;
                    for (char ch : set + "|") {
                        if (ch == '|') {
                            p.push_back(cur);
                            cur.clear();
                        } else {
                            cur += ch;
                        }
                    }
                    if (p.size() == 3 && !file(p[1]).empty()) {
                        a = file(p[0]), b = file(p[1]), c = file(p[2]);
                        break;
                    }
                    if (p.size() == 1 && !file(p[0]).empty()) {
                        b = file(p[0]);
                        break;
                    }
                }
            }
            if (!b.empty()) hornLines[name] = "horn " + dash(a) + " " + b + " " + dash(c);
        } else if (name == "emergencybrake") {
            const std::string a = file(kv["soundbegin"]), b = file(kv["soundmain"]), c = file(kv["soundend"]);
            if (!a.empty() || !b.empty()) emit("emergency " + dash(a) + " " + dash(b) + " " + dash(c));
        } else {
            static const std::map<std::string, std::string> kSingle{
                {"turbo", "turbo"}, {"tractionmotor", "motor"}, {"runningnoise", "running"}, {"oilpump", "oilpump"},
                {"fuelpump", "fuelpump"}, {"compressor", "compressor"}, {"sand", "sand"}, {"releaser", "releaser"},
                {"unbrake", "unbrake"}, {"airsound", "air"}, {"airsound2", "air_fill"}, {"airsound3", "air_emergency"},
                {"ignition", "ignition"}, {"buzzer", "buzzer"}, {"relay", "relay"}, {"radiostop", "radiostop"},
                {"airsound4", "air_wave"}, {"airsound5", "air_time"}, {"localbrakesound", "local_release"}, {"localbrakesound2", "local_apply"},
                {"couplerattach", "coupler_attach"}, {"couplerdetach", "coupler_detach"},
                {"brakehoseattach", "hose_attach"}, {"brakehosedetach", "hose_detach"}};
            const auto it = kSingle.find(name);
            if (it == kSingle.end()) continue;
            std::string f = file(kv["soundmain"]);
            if (f.empty() && t[i + 1] == "[" && i + 2 < t.size()) f = file(t[i + 2]);
            if (f.empty()) continue;
            emit(it->second + " " + f);
        }
        if (used) done.insert(name);
    }
    if (ctlKeys.contains("radiocall3_sw")) {
        if (const std::string f = file("24150_koliber_zew3"); !f.empty()) emit("radiocall3 " + f);
    }
    if (hornLines.contains("horn1")) emit(hornLines["horn1"]);
    if (hornLines.contains("horn2")) emit((hornLines.contains("horn1") ? "horn_high" : "horn") + hornLines["horn2"].substr(4));
    if (lines == 0) return 0;
    std::ofstream o(outDir / "sounds.txt", std::ios::binary);
    o << out;
    return lines;
}

// Moving cab parts named in the .mmd (key: { submodel rot|mov scale offset ... } or key: submodel rot ...).
u8 cabKindOf(const std::string& key) {
    if (key.starts_with("i-")) return kCabLamp;
    if (key.starts_with("radiostop") || key.starts_with("radiocall")) return kCabButton;
    if (key.find("channel") != std::string::npos && key.ends_with("_sw")) return kCabSelector;
    if (key.find("volume") != std::string::npos && key.ends_with("_sw")) return kCabKnob;
    if (key.ends_with("_bt")) return kCabButton;
    if (key.ends_with("_sw")) return kCabSwitch;
    if (key.find("ctrl") != std::string::npos || key.find("brake") != std::string::npos) return kCabLever;
    return kCabGauge;
}

// Keys without a built-in meaning become generic controls (kCtlGeneric + index in `generic`), none is dropped silently.
E3dControls cabControls(const fs::path& mmd, std::vector<Model785CabControl>& generic, std::set<std::string>& missing) {
    const auto& kKeys = cabControlKeys();
    std::vector<std::string> t;
    mmdTokens(mmd, t, 0);
    E3dControls out;
    for (usize i = 0; i + 4 < t.size(); ++i) {
        const std::string key = lower(t[i]);
        if (key.empty() || key.back() != ':') continue;
        const std::string name = key.substr(0, key.size() - 1);
        const bool lamp = name.starts_with("i-");
        usize j = i + 1;
        if (t[j] == "{") ++j;
        if (j + 3 >= t.size()) continue;
        const std::string motion = lower(t[j + 1]);
        if (!lamp && motion != "rot" && motion != "mov") continue;
        u8 ctl = kCtlNone;
        if (const auto k = kKeys.find(name); k != kKeys.end()) {
            ctl = k->second;
        } else {
            usize at = 0;
            while (at < generic.size() && generic[at].name != name) ++at;
            if (at == generic.size()) {
                if (generic.size() >= kCtlGenericCount) {
                    missing.insert("cab control " + name + " (limit " + std::to_string(kCtlGenericCount) + ")");
                    continue;
                }
                generic.push_back({name, cabKindOf(name)});
            }
            ctl = static_cast<u8>(kCtlGeneric + at);
        }
        E3dControl c;
        c.control = ctl;
        if (lamp) {
            c.motion = kMotionVisible;
            out.emplace(lower(t[j]), c);
            continue;
        }
        c.motion = motion == "mov" ? kMotionMove : kMotionRotate;
        c.scale = static_cast<float>(std::atof(t[j + 2].c_str()));
        if (ctl == kCtlIndependent) c.scale *= 10.f; // MaSzyna drives the gauge with the local brake position 0..LocalBrakePosNo (10)
        c.offset = static_cast<float>(std::atof(t[j + 3].c_str()));
        out.emplace(lower(t[j]), c);
    }
    return out;
}

// First value after `key:` in the .mmd with includes (case-insensitive, "#..." cut off), "" when absent.
std::string mmdValue(const fs::path& mmd, const std::string& key) {
    std::vector<std::string> t;
    mmdTokens(mmd, t, 0);
    for (usize i = 0; i + 1 < t.size(); ++i) {
        if (lower(t[i]) != key + ":") continue;
        std::string v = t[i + 1];
        if (const auto h = v.find('#'); h != std::string::npos) v.resize(h);
        std::replace(v.begin(), v.end(), '\\', '/');
        return v;
    }
    return {};
}

fs::path defaultMmd(const E3dImportOptions& o) {
    if (!o.mmdFile.empty()) return o.mmdFile;
    fs::path m = o.e3dFile;
    m.replace_extension(".mmd");
    return m;
}

// Appends `extra` (materials re-indexed) to `model`.
void appendModel(Model785& model, Model785&& extra) {
    const u32 base = static_cast<u32>(model.materials.size());
    for (Model785Material& m : extra.materials) model.materials.push_back(std::move(m));
    if (!extra.cabControls.empty()) model.cabControls = std::move(extra.cabControls);
    for (Model785Part& p : extra.parts) {
        p.material += base;
        model.parts.push_back(std::move(p));
    }
}

std::vector<std::string> e3dTextureNames(const fs::path& e3dFile) {
    std::ifstream in(e3dFile, std::ios::binary);
    const std::vector<u8> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::string> out;
    if (d.size() < 8 || std::memcmp(d.data(), "E3D0", 4) != 0) return out;
    const usize end = std::min<usize>(d.size(), rd<u32>(d, 4));
    for (usize o = 8; o + 8 <= end;) {
        const u32 n = rd<u32>(d, o + 4);
        if (n < 8 || o + n > end) break;
        if (std::memcmp(d.data() + o, "TEX0", 4) == 0) {
            std::string cur;
            for (usize i = o + 8; i < o + n; ++i) {
                if (d[i] == 0) {
                    std::replace(cur.begin(), cur.end(), '\\', '/');
                    out.push_back(lower(cur));
                    cur.clear();
                } else {
                    cur += static_cast<char>(d[i]);
                }
            }
        }
        o += n;
    }
    return out;
}

fs::path skinSource(const fs::path& dir, const std::string& stem, const fs::path& root) {
    if (fs::path p = tryDds(dir / "skins" / stem); !p.empty()) return p;
    if (fs::path p = tryDds(dir / stem); !p.empty()) return p;
    if (fs::path p = resolveSource(stem, dir, root); !p.empty()) return p;
    return resolveSource(stem + ",1", dir, root);
}

// Replaceable textures 2..4 of a painting (<stem>,N.mat in MaSzyna) -> skins/<stem>,N.dds.
void copySkinSlots(const fs::path& dir, const std::string& stem, const fs::path& root, const fs::path& skinsOut, const Ps1Options* ps1 = nullptr) {
    for (int slot = 2; slot <= 4; ++slot) {
        const std::string name = stem + "," + std::to_string(slot);
        if (const fs::path src = resolveSource(name, dir, root); !src.empty()) copyDds(src, skinsOut / (name + ".dds"), true, ps1, true);
    }
}

} // namespace

E3dSources scanE3dSources(const fs::path& e3dFile) {
    E3dSources out;
    std::error_code ec;
    const fs::path dir = e3dFile.parent_path();
    std::set<std::string> seen;
    for (const auto& e : fs::directory_iterator(dir / "skins", ec)) {
        if (e.is_regular_file() && lower(e.path().extension().string()) == ".dds" && seen.insert(lower(e.path().stem().string())).second)
            out.skins.push_back(e.path().stem().string());
    }
    std::set<std::string> used;
    for (const std::string& t : e3dTextureNames(e3dFile)) used.insert(fs::path(t).filename().string());
    const fs::path root = findRoot(e3dFile);
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file() || lower(e.path().extension().string()) != ".mat") continue;
        const std::string stem = e.path().stem().string();
        const std::string l = lower(stem);
        if (stem.find(',') != std::string::npos || used.contains(l) || seen.contains(l)) continue;
        if (l.ends_with("_normal") || skinSource(dir, stem, root).empty()) continue;
        seen.insert(l);
        out.skins.push_back(stem);
    }
    const std::string prefix = lower(e3dFile.stem().string()) + "-";
    std::sort(out.skins.begin(), out.skins.end(), [&](const std::string& a, const std::string& b) {
        const bool pa = lower(a).starts_with(prefix), pb = lower(b).starts_with(prefix);
        return pa != pb ? pa : lower(a) < lower(b);
    });
    for (const auto& e : fs::directory_iterator(dir / "normals", ec)) {
        if (e.is_regular_file() && lower(e.path().extension().string()) == ".dds") out.normals.push_back(e.path().stem().string());
    }
    std::sort(out.normals.begin(), out.normals.end());
    return out;
}

namespace {
} // namespace

std::vector<std::string> listDds(const fs::path& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file() && lower(e.path().extension().string()) == ".dds") out.push_back(e.path().stem().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

Result<std::string> addSkins(const fs::path& modelDir, const fs::path& srcDir, const std::vector<SkinEntry>& skins, const Ps1Options* ps1) {
    std::vector<SkinEntry> list = loadSkinList(modelDir);
    std::string failed;
    for (const SkinEntry& s : skins) {
        const fs::path src = skinSource(srcDir, s.stem, findRoot(srcDir / "x.e3d"));
        if (src.empty() || !copyDds(src, modelDir / "skins" / (s.stem + ".dds"), true, ps1, true)) {
            failed += (failed.empty() ? "skin " : ", ") + s.stem;
            continue;
        }
        copySkinSlots(srcDir, s.stem, findRoot(srcDir / "x.e3d"), modelDir / "skins", ps1);
        const auto it = std::find_if(list.begin(), list.end(), [&](const SkinEntry& e) { return e.stem == s.stem; });
        if (it != list.end()) it->number = s.number;
        else list.push_back(s);
    }
    if (auto r = saveSkinList(modelDir, list); !r) return r.error();
    return failed;
}

Result<bool> removeSkin(const fs::path& modelDir, const std::string& stem) {
    std::vector<SkinEntry> list = loadSkinList(modelDir);
    const auto it = std::find_if(list.begin(), list.end(), [&](const SkinEntry& e) { return e.stem == stem; });
    if (it == list.end()) return Error{"no painting " + stem};
    const SkinEntry gone = *it;
    list.erase(it);
    if (auto r = saveSkinList(modelDir, list); !r) return r.error();
    std::error_code ec;
    if (std::none_of(list.begin(), list.end(), [&](const SkinEntry& e) { return e.texture() == gone.texture(); })) {
        fs::remove(modelDir / "skins" / (gone.texture() + ".dds"), ec);
        for (int slot = 2; slot <= 4; ++slot) fs::remove(modelDir / "skins" / (gone.texture() + "," + std::to_string(slot) + ".dds"), ec);
    }
    if (!gone.model.empty() && std::none_of(list.begin(), list.end(), [&](const SkinEntry& e) { return e.model == gone.model; })) {
        fs::remove(modelDir / gone.modelFile(), ec);
    }
    return true;
}

void decimateModel(Model785& model, const Ps1Options& o) {
    if (!o.enabled) return;
    std::atomic<usize> next{0};
    auto work = [&] {
        for (usize k = next++; k < model.parts.size(); k = next++) ps1Decimate(model.parts[k].mesh, model.parts[k].group, o);
    };
    const usize workers = std::clamp<usize>(std::thread::hardware_concurrency(), 1, 16);
    std::vector<std::thread> pool;
    for (usize w = 1; w < workers && w < model.parts.size(); ++w) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
}

Result<std::string> importE3d(const E3dImportOptions& o) {
    std::ifstream in(o.e3dFile, std::ios::binary);
    if (!in) return Error{"Cannot open " + o.e3dFile.string()};
    const std::vector<u8> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const fs::path srcDir = o.e3dFile.parent_path();
    const fs::path mmd = defaultMmd(o);
    const fs::path vehDir = mmd.parent_path();
    const fs::path root = findRoot(o.e3dFile);
    std::string report;
    std::set<std::string> missing, soundMissing;
    std::future<int> soundFuture;
    if (o.sounds) soundFuture = std::async(std::launch::async, [&] { return copySounds(mmd, root, o.outDir, soundMissing); });
    int copied = 0;
    struct PendingTex {
        fs::path src;
        std::string rel, name;
    };
    std::vector<PendingTex> pending;
    std::set<std::string> queued;
    auto resolver = [&](const std::string& name) -> std::string {
        fs::path src = resolveSource(name, srcDir, root);
        if (src.empty() && vehDir != srcDir) src = resolveSource(name, vehDir, root);
        if (src.empty()) {
            missing.insert(name);
            return {};
        }
        const std::string rel = "tex/" + safeName(name) + ".dds";
        if (queued.insert(rel).second) pending.push_back({src, rel, name});
        return rel;
    };
    auto model = convertE3d(bytes, resolver, kExterior, nullptr, mmdValue(mmd, "animwheelprefix"));
    if (!model) return model.error();
    decimateModel(model.value(), o.ps1);
    int extras = 0;
    for (const auto& [key, group] : {std::pair<std::string, u8>{"lowpolyinterior", kInterior}, {"cab1model", kCab}}) {
        std::string file = mmdValue(mmd, key);
        if (file.empty() || lower(file) == "none") continue;
        fs::path path = vehDir / fs::path(file).replace_extension(".e3d");
        std::ifstream ein(path, std::ios::binary);
        if (!ein) {
            missing.insert(key + " " + path.filename().string());
            continue;
        }
        const std::vector<u8> eb((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
        std::vector<Model785CabControl> generic;
        const E3dControls controls = group == kCab ? cabControls(mmd, generic, missing) : E3dControls{};
        auto extra = convertE3d(eb, resolver, group, &controls);
        if (extra) extra.value().cabControls = std::move(generic);
        if (!extra) {
            missing.insert(key + ": " + extra.error().message);
            continue;
        }
        decimateModel(extra.value(), o.ps1);
        appendModel(model.value(), std::move(extra).value());
        if (group == kCab) {
            std::vector<std::string> t;
            mmdTokens(mmd, t, 0);
            for (usize i = 0; i + 3 < t.size(); ++i) {
                if (lower(t[i]) != "driver1sitpos:") continue;
                const glm::vec3 raw(std::atof(t[i + 1].c_str()), std::atof(t[i + 2].c_str()), std::atof(t[i + 3].c_str()));
                model.value().hasDriverEye = true;
                model.value().driverEye = raw;
                break;
            }
        }
        ++extras;
    }
    {
        std::vector<char> okTex(pending.size(), 0);
        std::atomic<usize> next{0};
        auto work = [&] {
            for (usize k = next++; k < pending.size(); k = next++) okTex[k] = copyDds(pending[k].src, o.outDir / pending[k].rel, true, &o.ps1) ? 1 : 0;
        };
        const usize workers = std::clamp<usize>(std::thread::hardware_concurrency(), 1, 16);
        std::vector<std::thread> pool;
        for (usize w = 1; w < workers && w < pending.size(); ++w) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
        for (usize k = 0; k < pending.size(); ++k) {
            if (okTex[k]) ++copied;
            else missing.insert(pending[k].name + " (unsupported DDS)");
        }
    }
    int skins = 0, normals = 0;
    if (!o.skins.empty()) {
        auto added = addSkins(o.outDir, vehDir, o.skins, &o.ps1);
        if (!added) return added.error();
        skins = static_cast<int>(o.skins.size());
        if (!added.value().empty()) missing.insert(added.value());
    }
    for (const std::string& s : o.normals) {
        if (copyDds(vehDir / "normals" / (s + ".dds"), o.outDir / "normals" / (s + ".dds"), false)) ++normals;
        else missing.insert("normal " + s);
    }
    const int sounds = soundFuture.valid() ? soundFuture.get() : 0;
    missing.insert(soundMissing.begin(), soundMissing.end());
    const int soundLines = o.sounds ? writeSoundList(mmd, o.outDir) : 0;
    if (auto r = saveModel785(o.outDir / o.modelFile, model.value()); !r) return r.error();
    usize tris = 0;
    for (const Model785Part& p : model.value().parts) tris += p.mesh.indices.size() / 3;
    report = std::to_string(model.value().parts.size()) + " parts, " + std::to_string(tris) + " triangles, " +
             std::to_string(copied) + " textures, " + std::to_string(skins) + " skins, " + std::to_string(normals) + " normal maps, " + std::to_string(sounds) + " sounds (" + std::to_string(soundLines) + " in sounds.txt), " + std::to_string(extras) + " interior/cab models" + report;
    int shown = 0;
    for (const std::string& m : missing) {
        if (++shown > 12) {
            report += "\n... and " + std::to_string(missing.size() - 12) + " more missing";
            break;
        }
        report += "\nmissing: " + m;
    }
    return report;
}

fs::path mmdModelE3d(const fs::path& mmd) {
    const std::string v = mmdValue(mmd, "models");
    if (v.empty()) return {};
    fs::path p = mmd.parent_path() / v;
    p.replace_extension(".e3d");
    std::error_code ec;
    return fs::is_regular_file(p, ec) ? p : fs::path{};
}

namespace {

std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    for (usize at = 0;;) {
        const auto c = s.find(',', at);
        out.push_back(s.substr(at, c == std::string::npos ? std::string::npos : c - at));
        if (c == std::string::npos) return out;
        at = c + 1;
    }
}

u64 fileHash(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    u64 h = 1469598103934665603ull;
    std::vector<char> buf(1 << 16);
    while (in.read(buf.data(), static_cast<std::streamsize>(buf.size())) || in.gcount() > 0) {
        for (std::streamsize i = 0; i < in.gcount(); ++i) h = (h ^ static_cast<u8>(buf[static_cast<usize>(i)])) * 1099511628211ull;
        if (!in) break;
    }
    return h;
}

bool skinLike(const std::string& lowerStem) {
    for (const char* s : {"_normal", "_summer", "_winter", "_autumn", "_spring"}) {
        if (lowerStem.ends_with(s)) return false;
    }
    return lowerStem.find(',') == std::string::npos;
}

} // namespace

std::vector<VehicleGroup> scanVehicleFolder(const fs::path& dir) {
    std::vector<VehicleVariant> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file() || lower(e.path().extension().string()) != ".mmd") continue;
        if (const fs::path e3d = mmdModelE3d(e.path()); !e3d.empty()) out.push_back({e.path().stem().string(), e.path(), e3d, {}});
    }
    if (out.empty()) return {};
    std::sort(out.begin(), out.end(), [](const VehicleVariant& a, const VehicleVariant& b) { return lower(a.name) < lower(b.name); });
    std::map<std::string, usize> byName;
    for (usize i = 0; i < out.size(); ++i) byName.emplace(lower(out[i].name), i);
    const fs::path root = findRoot(dir / "x.e3d");
    std::vector<std::pair<std::optional<usize>, SkinEntry>> found;
    std::set<std::string> seen;
    auto add = [&](const std::string& stem, const std::string& variant, const std::string& number) {
        const std::string l = lower(stem);
        if (!skinLike(l) || seen.contains(l) || skinSource(dir, stem, root).empty()) return;
        seen.insert(l);
        const auto v = byName.find(lower(variant));
        found.emplace_back(v == byName.end() ? std::nullopt : std::optional<usize>(v->second), SkinEntry{l, number, {}, {}});
    };
    std::ifstream txt(dir / "textures.txt", std::ios::binary);
    std::vector<std::string> header;
    for (std::string line; std::getline(txt, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (header.empty() && line.starts_with("!=")) header = splitComma(lower(line.substr(2)));
        const auto eq = line.find('=');
        if (line.empty() || eq == std::string::npos || std::strchr("!*@/", line[0])) continue;
        const fs::path left = line.substr(0, eq);
        const std::string ext = lower(left.extension().string());
        if (ext != ".dds" && ext != ".mat" && ext != ".tga") continue;
        const std::vector<std::string> f = splitComma(line.substr(eq + 1));
        add(left.stem().string(), f[0], f.size() > 3 && !f[3].empty() && f[3] != "?" ? f[3] : left.stem().string());
    }
    if (found.empty()) {
        for (const auto& e : fs::directory_iterator(dir / "skins", ec)) {
            if (e.is_regular_file() && lower(e.path().extension().string()) == ".dds") add(e.path().stem().string(), e.path().stem().string(), e.path().stem().string());
        }
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (e.is_regular_file() && lower(e.path().extension().string()) == ".mat") add(e.path().stem().string(), e.path().stem().string(), e.path().stem().string());
        }
    }
    for (usize i = 0; i < out.size(); ++i) {
        const bool has = std::any_of(found.begin(), found.end(), [&](const auto& f) { return f.first == i; });
        if (!has) add(out[i].name, out[i].name, out[i].name);
    }
    std::string series = lower(dir.filename().string());
    if (const auto v = series.rfind("_v"); v != std::string::npos) series.resize(v);
    // Multiple units ("!=z,<member>,<member>,..."): every member (31WE-A, 31WE-B, ...) is a vehicle of its own.
    const bool units = header.size() > 2 && header[0] == "z";
    std::vector<std::string> groupOf(out.size());
    if (units) {
        for (usize i = 0; i < out.size(); ++i) {
            const std::string n = lower(out[i].name);
            for (usize k = 1; k < header.size(); ++k) {
                if (n.starts_with(header[k]) && header[k].size() > groupOf[i].size()) groupOf[i] = header[k];
            }
            if (groupOf[i].empty()) groupOf[i] = n.substr(0, n.find('_'));
        }
    }
    std::vector<std::string> keys;
    for (const std::string& g : groupOf) {
        if (std::find(keys.begin(), keys.end(), g) == keys.end()) keys.push_back(g);
    }
    std::vector<usize> count(out.size(), 0);
    for (const auto& [v, s] : found) {
        if (v) ++count[*v];
    }
    std::vector<VehicleGroup> groups;
    for (const std::string& key : keys) {
        std::vector<usize> idx;
        for (usize i = 0; i < out.size(); ++i) {
            if (groupOf[i] == key) idx.push_back(i);
        }
        auto better = [&](usize a, usize b) {
            if (count[a] != count[b]) return count[a] > count[b];
            return lower(out[a].name).starts_with(series) && !lower(out[b].name).starts_with(series);
        };
        usize def = idx.front();
        for (usize i : idx) {
            if (better(i, def)) def = i;
        }
        VehicleGroup g;
        g.name = key;
        g.variants.push_back(out[def]);
        for (usize i : idx) {
            if (i != def) g.variants.push_back(out[i]);
        }
        for (const auto& [v, s] : found) {
            if (v ? std::find(idx.begin(), idx.end(), *v) != idx.end() : !units) {
                const usize at = v ? static_cast<usize>(std::find_if(g.variants.begin(), g.variants.end(), [&](const VehicleVariant& x) { return x.mmd == out[*v].mmd; }) - g.variants.begin()) : 0;
                g.variants[at].skins.push_back(s);
            }
        }
        for (usize i = 1; i < g.variants.size(); ++i) {
            if (!g.variants[i].skins.empty()) continue;
            for (const SkinEntry& s : g.variants[0].skins) g.variants[i].skins.push_back({lower(g.variants[i].name) + "_" + s.stem, s.number, {}, s.texture()});
        }
        groups.push_back(std::move(g));
    }
    return groups;
}

Result<std::string> importVehicleFolder(const std::vector<VehicleVariant>& variants, const fs::path& outDir, bool normals, const Ps1Options& ps1) {
    if (variants.empty()) return Error{"no .mmd with an existing model in the folder"};
    const fs::path dir = variants.front().mmd.parent_path();
    const fs::path root = findRoot(dir / "x.e3d");
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(outDir, ec)) {
        if (e.is_regular_file() && lower(e.path().extension().string()) == ".785m") fs::remove(e.path(), ec);
    }
    std::map<std::string, std::string> modelOf;
    std::vector<SkinEntry> list;
    std::string report, missing;
    int models = 0;
    struct ModelTask {
        usize variant = 0;
        std::string model;
        E3dImportOptions o;
        bool ok = false;
        std::string text;
    };
    std::vector<ModelTask> tasks;
    std::map<std::string, usize> taskOf;
    std::vector<usize> variantTask(variants.size(), 0);
    std::vector<usize> listTask;
    for (usize i = 0; i < variants.size(); ++i) {
        const VehicleVariant& v = variants[i];
        const std::string key = std::to_string(fileHash(v.e3d)) + "|" + lower(mmdValue(v.mmd, "cab1model")) + "|" +
                                lower(mmdValue(v.mmd, "lowpolyinterior")) + "|" + lower(mmdValue(v.mmd, "animwheelprefix"));
        auto it = taskOf.find(key);
        if (it == taskOf.end()) {
            ModelTask t;
            t.variant = i;
            t.model = i == 0 ? std::string{} : safeName(lower(v.name));
            t.o.e3dFile = v.e3d;
            t.o.mmdFile = v.mmd;
            t.o.outDir = outDir;
            t.o.modelFile = (t.model.empty() ? std::string("model") : t.model) + ".785m";
            t.o.sounds = i == 0;
            t.o.ps1 = ps1;
            if (normals && i == 0) t.o.normals = listDds(dir / "normals");
            it = taskOf.emplace(key, tasks.size()).first;
            tasks.push_back(std::move(t));
        }
        variantTask[i] = it->second;
        for (SkinEntry sk : v.skins) {
            sk.model = tasks[it->second].model;
            list.push_back(std::move(sk));
            listTask.push_back(it->second);
        }
    }
    auto skinJob = [&]() -> std::pair<int, std::string> {
        int copiedSkins = 0;
        std::string missingSkins;
        std::vector<const SkinEntry*> todo;
        std::vector<fs::path> sources;
        for (const SkinEntry& s : list) {
            if (!s.file.empty()) continue;
            todo.push_back(&s);
            sources.push_back(skinSource(dir, s.stem, root));
        }
        std::vector<char> done(todo.size(), 0);
        const usize workers = std::clamp<usize>(std::thread::hardware_concurrency(), 1, 8);
        std::atomic<usize> next{0};
        auto work = [&] {
            for (usize k = next++; k < todo.size(); k = next++) {
                done[k] = !sources[k].empty() && copyDds(sources[k], outDir / "skins" / (todo[k]->stem + ".dds"), true, &ps1, true) ? 1 : 0;
            }
        };
        std::vector<std::thread> pool;
        for (usize w = 1; w < workers && w < todo.size(); ++w) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
        for (usize k = 0; k < todo.size(); ++k) {
            if (done[k]) ++copiedSkins;
            else missingSkins += (missingSkins.empty() ? "" : ", ") + todo[k]->stem;
            copySkinSlots(dir, todo[k]->stem, root, outDir / "skins", &ps1);
        }
        return {copiedSkins, missingSkins};
    };
    auto skinFuture = std::async(std::launch::async, skinJob);
    {
        std::atomic<usize> next{0};
        auto work = [&] {
            for (usize k = next++; k < tasks.size(); k = next++) {
                auto r = importE3d(tasks[k].o);
                tasks[k].ok = static_cast<bool>(r);
                tasks[k].text = r ? r.value() : r.error().message;
            }
        };
        const usize workers = std::clamp<usize>(std::thread::hardware_concurrency(), 1, 8);
        std::vector<std::thread> pool;
        for (usize w = 1; w < workers && w < tasks.size(); ++w) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
    }
    if (!tasks.empty() && !tasks.front().ok) return Error{tasks.front().text};
    std::vector<char> reported(tasks.size(), 0);
    for (usize i = 0; i < variants.size(); ++i) {
        const VehicleVariant& v = variants[i];
        const ModelTask& t = tasks[variantTask[i]];
        if (!reported[variantTask[i]]) {
            reported[variantTask[i]] = 1;
            if (!t.ok) {
                report += "\n" + v.name + ": " + t.text;
            } else {
                report += "\n" + v.name + " (" + v.e3d.filename().string() + "): " + (i == 0 ? t.text : t.text.substr(0, t.text.find('\n')));
                ++models;
            }
        }
    }
    auto [copied, missingSkins] = skinFuture.get();
    missing = missingSkins;
    for (usize k = list.size(); k-- > 0;) {
        if (!tasks[listTask[k]].ok) list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
    }
    if (auto r = saveSkinList(outDir, list); !r) return r.error();
    return std::to_string(variants.size()) + " variants, " + std::to_string(models) + " models, " + std::to_string(list.size()) +
           " paintings (" + std::to_string(copied) + " textures)" + (missing.empty() ? "" : "\nmissing paintings: " + missing) + report;
}

int importE3dSounds(const fs::path& mmd, const fs::path& modelDir) {
    std::set<std::string> missing;
    copySounds(mmd, findRoot(mmd.parent_path() / "x.e3d"), modelDir, missing);
    return writeSoundList(mmd, modelDir);
}

} // namespace te::assets
