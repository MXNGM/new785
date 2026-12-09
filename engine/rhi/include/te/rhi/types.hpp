#pragma once

// RHI resource types and descriptors. Vulkan-shaped: resources are created from
// immutable descriptors, bound through groups/slots (descriptor sets), and all
// pipeline state is baked into a Pipeline object.

#include "te/core/handle.hpp"
#include "te/core/types.hpp"

#include <string>
#include <vector>

namespace te::rhi {

struct BufferTag {};
struct TextureTag {};
struct SamplerTag {};
struct PipelineTag {};
using BufferHandle = Handle<BufferTag>;
using TextureHandle = Handle<TextureTag>;
using SamplerHandle = Handle<SamplerTag>;
using PipelineHandle = Handle<PipelineTag>;

// Binding model: (group, slot). group 0 = per frame, 1 = material/pass, 2 = per draw.
inline constexpr u32 kSlotsPerGroup = 8;
inline constexpr u32 kMaxGroups = 4;

enum class Format : u8 {
    Unknown,
    // color / vertex
    R8_UNORM, RG8_UNORM, RGBA8_UNORM, RGBA8_SRGB,
    R16F, RG16F, RGBA16F,
    R32F, RG32F, RGB32F, RGBA32F,
    R11G11B10F, R32_UINT,
    RGB10A2_SNORM, // vertex attribute only (packed normals)
    // depth
    D32F,
    // block compressed (4x4)
    BC1_SRGB, BC3_SRGB, BC4_UNORM, BC5_UNORM, BC7_SRGB,
};

enum class BufferUsage : u8 { Vertex = 1, Index = 2, Uniform = 4, Storage = 8, Indirect = 16 };
[[nodiscard]] constexpr BufferUsage operator|(BufferUsage a, BufferUsage b) noexcept {
    return static_cast<BufferUsage>(static_cast<u8>(a) | static_cast<u8>(b));
}

struct BufferDesc {
    usize size = 0;
    BufferUsage usage = BufferUsage::Vertex;
    const void* initialData = nullptr;
    std::string debugName;
};

struct TextureDesc {
    u32 width = 1;
    u32 height = 1;
    u32 mipLevels = 1;
    Format format = Format::RGBA8_UNORM;
    bool renderTarget = false;
    std::string debugName;
};

enum class Filter : u8 { Nearest, Linear };
enum class AddressMode : u8 { Repeat, ClampToEdge };

struct SamplerDesc {
    Filter minFilter = Filter::Linear;
    Filter magFilter = Filter::Linear;
    Filter mipFilter = Filter::Linear;
    AddressMode addressU = AddressMode::Repeat;
    AddressMode addressV = AddressMode::Repeat;
    f32 maxAnisotropy = 1.f;
};

enum class Topology : u8 { Triangles, TriangleStrip, Lines };
enum class CullMode : u8 { None, Back, Front };
enum class CompareOp : u8 { Never, Less, LessEqual, Greater, GreaterEqual, Equal, Always };
enum class BlendMode : u8 { Opaque, Alpha, Additive };
enum class IndexType : u8 { U16, U32 };

struct VertexAttribute {
    u32 location = 0;
    u32 bufferSlot = 0;
    Format format = Format::RGB32F;
    u32 offset = 0;
};

struct VertexBufferLayout {
    u32 stride = 0;
    bool perInstance = false;
};

struct VertexLayout {
    std::vector<VertexBufferLayout> buffers;
    std::vector<VertexAttribute> attributes;
};

struct PipelineDesc {
    std::string debugName;
    std::string vertexSource;   // GLSL 450 (SPIR-V compatible style)
    std::string fragmentSource;
    VertexLayout vertexLayout;
    Topology topology = Topology::Triangles;
    CullMode cullMode = CullMode::Back;
    bool depthTest = true;
    bool depthWrite = true;
    CompareOp depthCompare = CompareOp::GreaterEqual; // reversed-Z
    BlendMode blend = BlendMode::Opaque;
    Format colorFormat = Format::R11G11B10F;
    Format depthFormat = Format::D32F; // Unknown = no depth
};

enum class LoadOp : u8 { Load, Clear, DontCare };

struct RenderPassDesc {
    TextureHandle color;          // null handle = backbuffer
    LoadOp colorLoad = LoadOp::Clear;
    f32 clearColor[4] = {0.f, 0.f, 0.f, 1.f};
    TextureHandle depth;          // null handle = no depth attachment
    LoadOp depthLoad = LoadOp::Clear;
    f32 clearDepth = 0.f;         // reversed-Z: far = 0
    const char* debugName = "";
};

// CPU-writable memory valid for the current frame only (persistently mapped ring).
struct TransientAllocation {
    BufferHandle buffer;
    u32 offset = 0;
    u32 size = 0;
    void* data = nullptr;
};

struct DeviceInfo {
    std::string api;
    std::string vendor;
    std::string renderer;
    std::string version;
    i64 vramTotalKb = -1;
};

struct MemoryStats {
    u64 bufferBytes = 0;   // tracked by us
    u64 textureBytes = 0;  // tracked by us
    u64 transientBytesUsed = 0; // this frame
    u64 transientCapacity = 0;  // per frame
    i64 driverFreeKb = -1; // -1 = unknown
};

[[nodiscard]] u32 formatBytesPerBlock(Format f) noexcept;
[[nodiscard]] bool isCompressed(Format f) noexcept;
[[nodiscard]] usize textureLevelSize(Format f, u32 width, u32 height) noexcept;

} // namespace te::rhi
