#include "te/assets/model785.hpp"

#include "te/core/binary_io.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace te::assets {

namespace {
constexpr u32 kMagic = 0x4d353837; // "785M"
constexpr u32 kVersion = 7;
} // namespace

std::vector<u8> encodeModel785(const Model785& model) {
    ByteWriter w;
    w.write(kMagic);
    w.write(kVersion);
    for (float f : {model.boundsMin.x, model.boundsMin.y, model.boundsMin.z, model.boundsMax.x, model.boundsMax.y,
                    model.boundsMax.z}) {
        w.write(f);
    }
    w.write(static_cast<u8>(model.hasDriverEye));
    for (int i = 0; i < 3; ++i) w.write(model.driverEye[i]);
    w.write(static_cast<u32>(model.smoke.size()));
    for (const glm::vec3& s : model.smoke) {
        for (int i = 0; i < 3; ++i) w.write(s[i]);
    }
    w.write(static_cast<u32>(model.materials.size()));
    for (const Model785Material& m : model.materials) {
        w.writeString(m.name);
        w.writeString(m.texture);
        w.write(static_cast<u8>(m.skin ? std::max<u8>(m.skinSlot, 1) : 0));
        w.write(static_cast<u8>(m.emissive));
        for (int i = 0; i < 4; ++i) w.write(m.color[i]);
    }
    w.write(static_cast<u32>(model.parts.size()));
    for (const Model785Part& p : model.parts) {
        w.writeString(p.name);
        w.write(p.material);
        w.write(p.light);
        w.write(p.variant);
        w.write(p.group);
        w.write(p.control);
        w.write(p.motion);
        w.write(p.scale);
        w.write(p.offset);
        for (int i = 0; i < 3; ++i) w.write(p.axis[i]);
        for (int i = 0; i < 3; ++i) w.write(p.pivot[i]);
        w.write(p.minDistance);
        w.write(p.maxDistance);
        w.write(static_cast<u32>(p.mesh.vertices.size()));
        for (const MeshVertex& v : p.mesh.vertices) {
            for (int i = 0; i < 3; ++i) w.write(v.position[i]);
            for (int i = 0; i < 3; ++i) w.write(v.normal[i]);
            w.write(v.uv.x);
            w.write(v.uv.y);
        }
        w.write(static_cast<u32>(p.mesh.indices.size()));
        for (u32 i : p.mesh.indices) w.write(i);
    }
    w.write(static_cast<u32>(model.cabControls.size()));
    for (const Model785CabControl& cc : model.cabControls) {
        w.writeString(cc.name);
        w.write(cc.kind);
    }
    return w.take();
}

Result<Model785> decodeModel785(std::span<const u8> bytes) {
    ByteReader r(bytes);
    if (r.read<u32>() != kMagic) return Error{"not a 785M model"};
    const u32 version = r.read<u32>();
    if (version < 1 || version > kVersion) return Error{"unsupported 785M version"};
    Model785 m;
    for (int i = 0; i < 3; ++i) m.boundsMin[i] = r.read<float>();
    for (int i = 0; i < 3; ++i) m.boundsMax[i] = r.read<float>();
    if (version >= 4) {
        m.hasDriverEye = r.read<u8>() != 0;
        for (int i = 0; i < 3; ++i) m.driverEye[i] = r.read<float>();
    }
    if (version >= 6) {
        const u32 n = r.read<u32>();
        if (n > 64) return Error{"785M: bad smoke count"};
        m.smoke.resize(n);
        for (glm::vec3& s : m.smoke) {
            for (int i = 0; i < 3; ++i) s[i] = r.read<float>();
        }
    }
    const u32 mats = r.read<u32>();
    if (mats > 4096) return Error{"785M: bad material count"};
    for (u32 i = 0; i < mats && r.ok(); ++i) {
        Model785Material mat;
        mat.name = r.readString();
        mat.texture = r.readString();
        const u8 skin = r.read<u8>();
        mat.skin = skin != 0;
        mat.skinSlot = std::max<u8>(skin, 1);
        mat.emissive = r.read<u8>() != 0;
        for (int c = 0; c < 4; ++c) mat.color[c] = r.read<float>();
        m.materials.push_back(std::move(mat));
    }
    const u32 parts = r.read<u32>();
    if (parts > 65536) return Error{"785M: bad part count"};
    for (u32 i = 0; i < parts && r.ok(); ++i) {
        Model785Part p;
        p.name = r.readString();
        p.material = r.read<u32>();
        p.light = r.read<i8>();
        p.variant = r.read<u8>();
        if (version >= 2) p.group = r.read<u8>();
        if (version >= 3) {
            p.control = r.read<u8>();
            p.motion = r.read<u8>();
            p.scale = r.read<float>();
            p.offset = r.read<float>();
            for (int c = 0; c < 3; ++c) p.axis[c] = r.read<float>();
            for (int c = 0; c < 3; ++c) p.pivot[c] = r.read<float>();
            if (version >= 5) {
                p.minDistance = r.read<float>();
                p.maxDistance = r.read<float>();
            }
            if (p.control >= kCtlCount) return Error{"785M: bad control"};
        }
        const u32 vc = r.read<u32>();
        if (vc > r.remaining() / 32) return Error{"785M: truncated vertices"};
        p.mesh.vertices.resize(vc);
        for (MeshVertex& v : p.mesh.vertices) {
            for (int c = 0; c < 3; ++c) v.position[c] = r.read<float>();
            for (int c = 0; c < 3; ++c) v.normal[c] = r.read<float>();
            v.uv.x = r.read<float>();
            v.uv.y = r.read<float>();
        }
        const u32 ic = r.read<u32>();
        if (ic > r.remaining() / 4) return Error{"785M: truncated indices"};
        p.mesh.indices.resize(ic);
        for (u32& idx : p.mesh.indices) idx = r.read<u32>();
        if (!r.ok()) break;
        for (u32 idx : p.mesh.indices) {
            if (idx >= vc) return Error{"785M: index out of range"};
        }
        if (p.material >= m.materials.size()) return Error{"785M: bad material index"};
        m.parts.push_back(std::move(p));
    }
    if (version >= 7) {
        const u32 n = r.read<u32>();
        if (n > kCtlGenericCount) return Error{"785M: bad cab control count"};
        for (u32 i = 0; i < n && r.ok(); ++i) {
            Model785CabControl cc;
            cc.name = r.readString();
            cc.kind = r.read<u8>();
            m.cabControls.push_back(std::move(cc));
        }
    }
    for (const Model785Part& p : m.parts) {
        if (p.control >= kCtlGeneric && p.control - kCtlGeneric >= m.cabControls.size()) return Error{"785M: bad generic control"};
        if (p.control > kCtlLamp + 11 && p.control < kCtlGeneric) return Error{"785M: bad control"};
    }
    if (!r.ok()) return Error{"785M: truncated file"};
    return m;
}

std::vector<SkinEntry> loadSkinList(const std::filesystem::path& modelDir) {
    std::vector<SkinEntry> out;
    std::ifstream f(modelDir / "skins.txt");
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols;
        for (usize at = 0;;) {
            const auto tab = line.find('\t', at);
            cols.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
            if (tab == std::string::npos) break;
            at = tab + 1;
        }
        cols.resize(std::max<usize>(cols.size(), 4));
        out.push_back({cols[0], cols[1], cols[2], cols[3]});
    }
    return out;
}

Result<bool> saveSkinList(const std::filesystem::path& modelDir, const std::vector<SkinEntry>& skins) {
    std::error_code ec;
    std::filesystem::create_directories(modelDir, ec);
    std::ofstream f(modelDir / "skins.txt");
    if (!f) return Error{"cannot write " + (modelDir / "skins.txt").string()};
    f << "# painting <TAB> painted number [<TAB> model variant (model/<name>.785m) [<TAB> texture in skins/ if not the painting]]\n";
    for (const SkinEntry& s : skins) {
        f << s.stem << '\t' << s.number;
        if (!s.model.empty() || !s.file.empty()) f << '\t' << s.model;
        if (!s.file.empty()) f << '\t' << s.file;
        f << '\n';
    }
    return f.good() ? Result<bool>(true) : Result<bool>(Error{"write failed"});
}

Result<Model785> loadModel785(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return Error{"cannot open " + path.string()};
    const std::vector<u8> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto m = decodeModel785(bytes);
    if (!m) return Error{path.string() + ": " + m.error().message};
    return m;
}

Result<bool> saveModel785(const std::filesystem::path& path, const Model785& model) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary);
    if (!f) return Error{"cannot write " + path.string()};
    const std::vector<u8> bytes = encodeModel785(model);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return f.good() ? Result<bool>(true) : Result<bool>(Error{"write failed: " + path.string()});
}

} // namespace te::assets
