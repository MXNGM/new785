#include "te/assets/model_data.hpp"
#include "te/assets/texture_data.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

using namespace te;

TEST_CASE("DDS write/read round trip keeps format, size and mips") {
    assets::TextureData tex;
    tex.format = rhi::Format::BC1_SRGB;
    tex.width = 8;
    tex.height = 4;
    tex.mips = {std::vector<u8>(16, 0xAB), std::vector<u8>(8, 0xCD), std::vector<u8>(8, 0xEF)};
    const auto bytes = assets::writeDds(tex);
    auto back = assets::readDds(bytes);
    REQUIRE(back);
    CHECK(back.value().format == rhi::Format::BC1_SRGB);
    CHECK(back.value().width == 8);
    CHECK(back.value().height == 4);
    REQUIRE(back.value().mips.size() == 3);
    CHECK(back.value().mips[0] == tex.mips[0]);
    CHECK(back.value().mips[2] == tex.mips[2]);
}

TEST_CASE("DDS rejects truncated data") {
    assets::TextureData tex;
    tex.format = rhi::Format::BC5_UNORM;
    tex.width = tex.height = 4;
    tex.mips = {std::vector<u8>(16, 1)};
    auto bytes = assets::writeDds(tex);
    bytes.resize(bytes.size() - 1);
    CHECK_FALSE(assets::readDds(bytes));
}

TEST_CASE("glTF loader bakes node transforms and computes normals") {
    // One triangle (0,0,0) (1,0,0) (0,2,0), node translated by +10 on X, no normals/indices.
    const std::string json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
        "nodes":[{"mesh":0,"translation":[10,0,0]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,2,0]}],
        "bufferViews":[{"buffer":0,"byteLength":36}],
        "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAAEAAAAAA"}]})";
    const auto path = std::filesystem::temp_directory_path() / "te_test_triangle.gltf";
    {
        std::ofstream out(path);
        out << json;
    }
    auto model = assets::loadGltf(path);
    std::filesystem::remove(path);
    REQUIRE(model);
    REQUIRE(model.value().parts.size() == 1);
    const auto& mesh = model.value().parts[0].mesh;
    REQUIRE(mesh.vertices.size() == 3);
    CHECK(mesh.indices.size() == 3);
    CHECK(mesh.vertices[1].position.x == doctest::Approx(11.0));
    CHECK(mesh.vertices[2].position.y == doctest::Approx(2.0));
    CHECK(mesh.vertices[0].normal.z == doctest::Approx(1.0));
}

#include "te/assets/e3d_import.hpp"
#include "te/assets/model785.hpp"

TEST_CASE("model785: encode/decode round trip and bad data") {
    using namespace te::assets;
    Model785 m;
    m.materials.push_back({"skin", "", true, false, {1.f, 1.f, 1.f, 1.f}, 3});
    Model785Part p;
    p.name = "headlamp11_on";
    p.light = 0;
    p.variant = kWhenOn;
    p.mesh = makeBox();
    m.parts.push_back(p);
    m.smoke = {{0.5f, 4.2f, 3.1f}};
    const auto bytes = encodeModel785(m);
    const auto back = decodeModel785(bytes);
    REQUIRE(back.ok());
    CHECK(back.value().parts.size() == 1);
    CHECK(back.value().parts[0].light == 0);
    REQUIRE(back.value().smoke.size() == 1);
    CHECK(back.value().smoke[0].y == doctest::Approx(4.2f));
    CHECK(back.value().materials[0].skin);
    CHECK(back.value().materials[0].skinSlot == 3);
    CHECK(back.value().parts[0].variant == kWhenOn);
    CHECK(back.value().parts[0].mesh.indices.size() == m.parts[0].mesh.indices.size());
    CHECK_FALSE(decodeModel785(std::span<const te::u8>(bytes.data(), bytes.size() / 2)).ok());
    CHECK_FALSE(convertE3d(std::span<const te::u8>(bytes), nullptr).ok());
}

TEST_CASE("785m v7: generic cab controls round trip") {
    using namespace te::assets;
    Model785 m;
    m.materials.push_back({});
    Model785Part p;
    p.name = "blower_sw";
    p.control = kCtlGeneric + 1;
    p.mesh.vertices.resize(3);
    p.mesh.indices = {0, 1, 2};
    m.parts.push_back(p);
    m.cabControls = {{"a_bt", kCabButton}, {"motorblowersfront_sw", kCabSwitch}};
    const auto bytes = encodeModel785(m);
    const auto back = decodeModel785(bytes);
    REQUIRE(back.ok());
    REQUIRE(back.value().cabControls.size() == 2);
    CHECK(back.value().cabControls[1].name == "motorblowersfront_sw");
    CHECK(back.value().parts[0].control == kCtlGeneric + 1);
    m.parts[0].control = kCtlGeneric + 5;
    CHECK_FALSE(decodeModel785(encodeModel785(m)).ok());
}

TEST_CASE("e3d import: SU46 cab gets its own controls (needs I:/MaSZyna)") {
    namespace fs = std::filesystem;
    const fs::path mmd = "I:/MaSZyna/dynamic/pkp/su46_v2/303d.mmd";
    if (!fs::exists(mmd)) return;
    const auto groups = te::assets::scanVehicleFolder(mmd.parent_path());
    REQUIRE_FALSE(groups.empty());
    const fs::path out = fs::temp_directory_path() / "te_su46_import";
    std::error_code rmEc;
    fs::remove_all(out, rmEc);
    te::assets::VehicleVariant v;
    for (const auto& g : groups) {
        for (const auto& var : g.variants) {
            if (var.mmd.filename() == "303d.mmd") v = var;
        }
    }
    REQUIRE_FALSE(v.mmd.empty());
    v.skins.clear();
    const auto r = te::assets::importVehicleFolder({v}, out, false);
    REQUIRE(r.ok());
    const auto model = te::assets::loadModel785(out / "model.785m");
    REQUIRE(model.ok());
    bool blower = false, heating = false;
    for (const auto& c : model.value().cabControls) {
        blower = blower || c.name == "motorblowersfront_sw";
        heating = heating || c.name == "trainheating_sw";
    }
    CHECK(blower);
    CHECK(heating);
    bool channel = false, volume = false;
    for (const auto& c : model.value().cabControls) {
        channel = channel || (c.name == "radiochannel_sw" && c.kind == te::assets::kCabSelector);
        volume = volume || (c.name == "radiovolume_sw" && c.kind == te::assets::kCabKnob);
    }
    CHECK(channel);
    CHECK(volume);
    bool independentSpan = false;
    for (const auto& p : model.value().parts) {
        if (p.control == te::assets::kCtlIndependent && std::abs(p.scale) > 0.4f && std::abs(p.scale) < 0.6f) independentSpan = true;
    }
    CHECK(independentSpan);
    std::ifstream snd(out / "sounds.txt");
    const std::string soundText((std::istreambuf_iterator<char>(snd)), std::istreambuf_iterator<char>());
    bool genericSound = false;
    for (std::size_t at = 0; (at = soundText.find("ctl", at)) != std::string::npos; at += 3) {
        const std::size_t sp = soundText.find(' ', at);
        if (sp != std::string::npos && std::atoi(soundText.c_str() + sp + 1) >= te::assets::kCtlGeneric) genericSound = true;
    }
    CHECK(genericSound);
    CHECK(soundText.find("radiocall3 ") != std::string::npos);
    snd.close();
    fs::remove_all(out, rmEc);
}
