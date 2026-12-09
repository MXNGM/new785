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
