#include "te/rhi_gl/gl_device.hpp"

#include "te/core/log.hpp"
#include "te/core/profiler.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <variant>

// sRGB S3TC tokens (EXT_texture_sRGB), not part of the generated loader.
#ifndef GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT 0x8C4D
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT 0x8C4F
#endif

namespace te::rhi::gl {
namespace {

template <class... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};

struct GlFormat {
    GLenum internal = 0;
    GLenum format = 0;
    GLenum type = 0;
};

GlFormat toGl(Format f) {
    switch (f) {
    case Format::R8_UNORM: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
    case Format::RG8_UNORM: return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE};
    case Format::RGBA8_UNORM: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Format::RGBA8_SRGB: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Format::R16F: return {GL_R16F, GL_RED, GL_HALF_FLOAT};
    case Format::RG16F: return {GL_RG16F, GL_RG, GL_HALF_FLOAT};
    case Format::RGBA16F: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
    case Format::R32F: return {GL_R32F, GL_RED, GL_FLOAT};
    case Format::RG32F: return {GL_RG32F, GL_RG, GL_FLOAT};
    case Format::RGB32F: return {GL_RGB32F, GL_RGB, GL_FLOAT};
    case Format::RGBA32F: return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case Format::R11G11B10F: return {GL_R11F_G11F_B10F, GL_RGB, GL_UNSIGNED_INT_10F_11F_11F_REV};
    case Format::R32_UINT: return {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT};
    case Format::D32F: return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT};
    case Format::BC1_SRGB: return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT, 0, 0};
    case Format::BC3_SRGB: return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT, 0, 0};
    case Format::BC4_UNORM: return {GL_COMPRESSED_RED_RGTC1, 0, 0};
    case Format::BC5_UNORM: return {GL_COMPRESSED_RG_RGTC2, 0, 0};
    case Format::BC7_SRGB: return {GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM, 0, 0};
    case Format::Unknown: break;
    }
    return {};
}

struct GlAttribFormat {
    GLint size = 0;
    GLenum type = 0;
    bool normalized = false;
    bool integer = false;
};

GlAttribFormat toGlAttrib(Format f) {
    switch (f) {
    case Format::R32F: return {1, GL_FLOAT};
    case Format::RG32F: return {2, GL_FLOAT};
    case Format::RGB32F: return {3, GL_FLOAT};
    case Format::RGBA32F: return {4, GL_FLOAT};
    case Format::RG16F: return {2, GL_HALF_FLOAT};
    case Format::RGBA16F: return {4, GL_HALF_FLOAT};
    case Format::RGBA8_UNORM: return {4, GL_UNSIGNED_BYTE, true};
    case Format::RG8_UNORM: return {2, GL_UNSIGNED_BYTE, true};
    case Format::R32_UINT: return {1, GL_UNSIGNED_INT, false, true};
    case Format::RGB10A2_SNORM: return {4, GL_INT_2_10_10_10_REV, true};
    default: break;
    }
    TE_ASSERT_MSG(false, "Unsupported vertex attribute format");
    return {};
}

GLenum toGl(CompareOp op) {
    switch (op) {
    case CompareOp::Never: return GL_NEVER;
    case CompareOp::Less: return GL_LESS;
    case CompareOp::LessEqual: return GL_LEQUAL;
    case CompareOp::Greater: return GL_GREATER;
    case CompareOp::GreaterEqual: return GL_GEQUAL;
    case CompareOp::Equal: return GL_EQUAL;
    case CompareOp::Always: return GL_ALWAYS;
    }
    return GL_ALWAYS;
}

GLenum toGl(Topology t) {
    switch (t) {
    case Topology::Triangles: return GL_TRIANGLES;
    case Topology::TriangleStrip: return GL_TRIANGLE_STRIP;
    case Topology::Lines: return GL_LINES;
    }
    return GL_TRIANGLES;
}

GLenum minFilter(const SamplerDesc& d, bool hasMips) {
    if (!hasMips) {
        return d.minFilter == Filter::Linear ? GL_LINEAR : GL_NEAREST;
    }
    if (d.minFilter == Filter::Linear) {
        return d.mipFilter == Filter::Linear ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
    }
    return d.mipFilter == Filter::Linear ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
}

GLenum toGl(AddressMode m) { return m == AddressMode::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE; }

void GLAD_API_PTR debugCallback(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei, const GLchar* message,
                                const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
        return;
    }
    if (severity == GL_DEBUG_SEVERITY_HIGH || type == GL_DEBUG_TYPE_ERROR) {
        TE_LOG_ERROR("gl", "[{}] {}", id, message);
    } else {
        TE_LOG_WARN("gl", "[{}] {}", id, message);
    }
}

const char* glStr(GLenum name) {
    const auto* s = reinterpret_cast<const char*>(glGetString(name));
    return s ? s : "?";
}

void label(GLenum kind, GLuint id, const std::string& name) {
    if (!name.empty()) {
        glObjectLabel(kind, id, static_cast<GLsizei>(name.size()), name.c_str());
    }
}

constexpr GLuint bindingIndex(u32 group, u32 slot) { return group * kSlotsPerGroup + slot; }

struct GlBuffer {
    GLuint id = 0;
    usize size = 0;
};
struct GlTexture {
    GLuint id = 0;
    TextureDesc desc;
    usize bytes = 0;
};
struct GlSampler {
    GLuint id = 0;
};
struct GlPipeline {
    GLuint program = 0;
    GLuint vao = 0;
    std::array<u32, 8> strides{};
    GLenum topology = GL_TRIANGLES;
    CullMode cull = CullMode::Back;
    bool depthTest = true;
    bool depthWrite = true;
    GLenum depthFunc = GL_GEQUAL;
    BlendMode blend = BlendMode::Opaque;
};

class GlDevice final : public Device {
public:
    GlDevice() = default;
    ~GlDevice() override;

    Result<bool> init(const DeviceDesc& desc);

    const DeviceInfo& info() const override { return m_info; }
    MemoryStats memoryStats() const override;

    BufferHandle createBuffer(const BufferDesc& desc) override;
    void updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) override;
    void destroyBuffer(BufferHandle buffer) override;

    TextureHandle createTexture(const TextureDesc& desc) override;
    void updateTexture(TextureHandle texture, u32 mipLevel, const void* data, usize size) override;
    void destroyTexture(TextureHandle texture) override;

    SamplerHandle createSampler(const SamplerDesc& desc) override;
    void destroySampler(SamplerHandle sampler) override;

    Result<PipelineHandle> createPipeline(const PipelineDesc& desc) override;
    void destroyPipeline(PipelineHandle pipeline) override;

    TransientAllocation allocateTransient(usize size) override;

    std::vector<u8> readBackbuffer(u32 width, u32 height) override {
        std::vector<u8> pixels(static_cast<usize>(width) * height * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE,
                     pixels.data());
        // GL origin is bottom-left: flip to top-first rows.
        const usize row = static_cast<usize>(width) * 4;
        for (u32 y = 0; y < height / 2; ++y) {
            std::swap_ranges(pixels.begin() + static_cast<std::ptrdiff_t>(y * row),
                             pixels.begin() + static_cast<std::ptrdiff_t>((y + 1) * row),
                             pixels.begin() + static_cast<std::ptrdiff_t>((height - 1 - y) * row));
        }
        return pixels;
    }

    void setBackbufferSize(u32 width, u32 height) override {
        m_backbufferWidth = width;
        m_backbufferHeight = height;
    }
    void beginFrame() override;
    void submit(const CommandList& commands) override;
    void endFrame() override;

private:
    GLuint framebufferFor(TextureHandle color, TextureHandle depth);
    void applyPipelineState(const GlPipeline& p);
    void setDepthMask(bool write);

    DeviceInfo m_info;
    bool m_hasNvxMemInfo = false;
    bool m_hasAtiMemInfo = false;
    bool m_hasAniso = false;

    HandlePool<GlBuffer, BufferTag> m_buffers{256};
    HandlePool<GlTexture, TextureTag> m_textures{256};
    HandlePool<GlSampler, SamplerTag> m_samplers{32};
    HandlePool<GlPipeline, PipelineTag> m_pipelines{64};
    std::unordered_map<u64, GLuint> m_framebuffers;
    u64 m_bufferBytes = 0;
    u64 m_textureBytes = 0;

    // Transient ring: framesInFlight slots in one persistently mapped buffer.
    BufferHandle m_ring;
    std::byte* m_ringMapped = nullptr;
    usize m_ringSlotSize = 0;
    u32 m_framesInFlight = 3;
    u32 m_frameSlot = 0;
    usize m_ringOffset = 0;
    usize m_transientAlignment = 256;
    std::array<GLsync, 8> m_fences{};
    bool m_ringOverflowLogged = false;

    u32 m_backbufferWidth = 0;
    u32 m_backbufferHeight = 0;

    // State cache (reset every frame: ImGui and others touch GL state).
    struct StateCache {
        GLuint program = ~0u;
        int depthTest = -1;
        int depthWrite = -1;
        GLenum depthFunc = 0;
        int cull = -1;
        int blend = -1;
    } m_state;
};

GlDevice::~GlDevice() {
    for (auto& [key, fbo] : m_framebuffers) {
        glDeleteFramebuffers(1, &fbo);
    }
    if (m_ringMapped) {
        if (GlBuffer* ring = m_buffers.get(m_ring)) {
            glUnmapNamedBuffer(ring->id);
        }
    }
    for (GLsync& f : m_fences) {
        if (f) {
            glDeleteSync(f);
        }
    }
    m_buffers.forEach([](auto, GlBuffer& b) { glDeleteBuffers(1, &b.id); });
    m_textures.forEach([](auto, GlTexture& t) { glDeleteTextures(1, &t.id); });
    m_samplers.forEach([](auto, GlSampler& s) { glDeleteSamplers(1, &s.id); });
    m_pipelines.forEach([](auto, GlPipeline& p) {
        glDeleteProgram(p.program);
        glDeleteVertexArrays(1, &p.vao);
    });
}

Result<bool> GlDevice::init(const DeviceDesc& desc) {
    const int version = gladLoadGL(reinterpret_cast<GLADloadfunc>(desc.loader));
    if (version == 0) {
        return Error{"Failed to load OpenGL functions"};
    }
    const int major = GLAD_VERSION_MAJOR(version);
    const int minor = GLAD_VERSION_MINOR(version);
    m_info.api = "OpenGL";
    m_info.vendor = glStr(GL_VENDOR);
    m_info.renderer = glStr(GL_RENDERER);
    m_info.version = glStr(GL_VERSION);
    if (major < 4 || (major == 4 && minor < 5)) {
        return Error{std::format("OpenGL 4.5 required, driver provides {}.{} ({})", major, minor, m_info.renderer)};
    }

    if (desc.debug) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugCallback, nullptr);
    }
    m_hasNvxMemInfo = GLAD_GL_NVX_gpu_memory_info != 0;
    m_hasAtiMemInfo = GLAD_GL_ATI_meminfo != 0;
    m_hasAniso = GLAD_GL_EXT_texture_filter_anisotropic || GLAD_GL_ARB_texture_filter_anisotropic;
    if (m_hasNvxMemInfo) {
        GLint kb = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &kb);
        m_info.vramTotalKb = kb;
    }

    // Vulkan-like conventions: depth 0..1, CCW front faces, byte-aligned uploads.
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glFrontFace(GL_CCW);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    GLint uboAlign = 256;
    GLint ssboAlign = 256;
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &uboAlign);
    glGetIntegerv(GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT, &ssboAlign);
    m_transientAlignment = std::max<usize>({16, static_cast<usize>(uboAlign), static_cast<usize>(ssboAlign)});

    // Transient ring.
    m_framesInFlight = std::clamp<u32>(desc.framesInFlight, 1, static_cast<u32>(m_fences.size()));
    m_ringSlotSize = desc.transientBytesPerFrame;
    const usize ringSize = m_ringSlotSize * m_framesInFlight;
    GLuint ringId = 0;
    glCreateBuffers(1, &ringId);
    constexpr GLbitfield kFlags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    glNamedBufferStorage(ringId, static_cast<GLsizeiptr>(ringSize), nullptr, kFlags);
    m_ringMapped = static_cast<std::byte*>(glMapNamedBufferRange(ringId, 0, static_cast<GLsizeiptr>(ringSize), kFlags));
    if (!m_ringMapped) {
        return Error{"Failed to map transient ring buffer"};
    }
    label(GL_BUFFER, ringId, "TransientRing");
    m_ring = m_buffers.create(GlBuffer{ringId, ringSize});

    TE_LOG_INFO("gl", "{} | {} | GL {}", m_info.vendor, m_info.renderer, m_info.version);
    if (m_info.vramTotalKb > 0) {
        TE_LOG_INFO("gl", "VRAM total: {} MB", m_info.vramTotalKb / 1024);
    }
    return true;
}

MemoryStats GlDevice::memoryStats() const {
    MemoryStats s;
    s.bufferBytes = m_bufferBytes;
    s.textureBytes = m_textureBytes;
    s.transientBytesUsed = m_ringOffset;
    s.transientCapacity = m_ringSlotSize;
    GLint values[4] = {};
    if (m_hasNvxMemInfo) {
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, values);
        s.driverFreeKb = values[0];
    } else if (m_hasAtiMemInfo) {
        glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, values);
        s.driverFreeKb = values[0];
    }
    return s;
}

// --- Buffers ---

BufferHandle GlDevice::createBuffer(const BufferDesc& desc) {
    TE_ASSERT(desc.size > 0);
    GLuint id = 0;
    glCreateBuffers(1, &id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(desc.size), desc.initialData, GL_DYNAMIC_STORAGE_BIT);
    label(GL_BUFFER, id, desc.debugName);
    m_bufferBytes += desc.size;
    return m_buffers.create(GlBuffer{id, desc.size});
}

void GlDevice::updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) {
    GlBuffer* b = m_buffers.get(buffer);
    TE_ASSERT(b && offset + size <= b->size);
    if (b) {
        glNamedBufferSubData(b->id, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);
    }
}

void GlDevice::destroyBuffer(BufferHandle buffer) {
    if (GlBuffer* b = m_buffers.get(buffer)) {
        glDeleteBuffers(1, &b->id);
        m_bufferBytes -= b->size;
        m_buffers.destroy(buffer);
    }
}

// --- Textures ---

TextureHandle GlDevice::createTexture(const TextureDesc& desc) {
    const GlFormat f = toGl(desc.format);
    TE_ASSERT(f.internal != 0);
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &id);
    glTextureStorage2D(id, static_cast<GLsizei>(desc.mipLevels), f.internal, static_cast<GLsizei>(desc.width),
                       static_cast<GLsizei>(desc.height));
    label(GL_TEXTURE, id, desc.debugName);
    usize bytes = 0;
    for (u32 m = 0; m < desc.mipLevels; ++m) {
        bytes += textureLevelSize(desc.format, std::max(1u, desc.width >> m), std::max(1u, desc.height >> m));
    }
    m_textureBytes += bytes;
    return m_textures.create(GlTexture{id, desc, bytes});
}

void GlDevice::updateTexture(TextureHandle texture, u32 mip, const void* data, usize size) {
    GlTexture* t = m_textures.get(texture);
    TE_ASSERT(t && mip < t->desc.mipLevels);
    if (!t) {
        return;
    }
    const auto w = static_cast<GLsizei>(std::max(1u, t->desc.width >> mip));
    const auto h = static_cast<GLsizei>(std::max(1u, t->desc.height >> mip));
    const GlFormat f = toGl(t->desc.format);
    if (isCompressed(t->desc.format)) {
        glCompressedTextureSubImage2D(t->id, static_cast<GLint>(mip), 0, 0, w, h, f.internal,
                                      static_cast<GLsizei>(size), data);
    } else {
        glTextureSubImage2D(t->id, static_cast<GLint>(mip), 0, 0, w, h, f.format, f.type, data);
    }
}

void GlDevice::destroyTexture(TextureHandle texture) {
    GlTexture* t = m_textures.get(texture);
    if (!t) {
        return;
    }
    // Drop cached framebuffers that reference this texture.
    for (auto it = m_framebuffers.begin(); it != m_framebuffers.end();) {
        const auto colorValue = static_cast<u32>(it->first >> 32);
        const auto depthValue = static_cast<u32>(it->first & 0xffffffffu);
        if (colorValue == texture.value || depthValue == texture.value) {
            glDeleteFramebuffers(1, &it->second);
            it = m_framebuffers.erase(it);
        } else {
            ++it;
        }
    }
    glDeleteTextures(1, &t->id);
    m_textureBytes -= t->bytes;
    m_textures.destroy(texture);
}

// --- Samplers ---

SamplerHandle GlDevice::createSampler(const SamplerDesc& d) {
    GLuint id = 0;
    glCreateSamplers(1, &id);
    glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(minFilter(d, true)));
    glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, d.magFilter == Filter::Linear ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(id, GL_TEXTURE_WRAP_S, static_cast<GLint>(toGl(d.addressU)));
    glSamplerParameteri(id, GL_TEXTURE_WRAP_T, static_cast<GLint>(toGl(d.addressV)));
    if (m_hasAniso && d.maxAnisotropy > 1.f) {
        glSamplerParameterf(id, GL_TEXTURE_MAX_ANISOTROPY_EXT, d.maxAnisotropy);
    }
    return m_samplers.create(GlSampler{id});
}

void GlDevice::destroySampler(SamplerHandle sampler) {
    if (GlSampler* s = m_samplers.get(sampler)) {
        glDeleteSamplers(1, &s->id);
        m_samplers.destroy(sampler);
    }
}

// --- Pipelines ---

namespace {
Result<GLuint> compileShader(GLenum stage, const std::string& source, const std::string& name) {
    GLuint shader = glCreateShader(stage);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<usize>(std::max(len, 1)), '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        glDeleteShader(shader);
        return Error{std::format("{} ({}): {}", name, stage == GL_VERTEX_SHADER ? "vertex" : "fragment", log)};
    }
    return shader;
}
} // namespace

Result<PipelineHandle> GlDevice::createPipeline(const PipelineDesc& desc) {
    auto vs = compileShader(GL_VERTEX_SHADER, desc.vertexSource, desc.debugName);
    if (!vs) {
        return vs.error();
    }
    auto fs = compileShader(GL_FRAGMENT_SHADER, desc.fragmentSource, desc.debugName);
    if (!fs) {
        glDeleteShader(vs.value());
        return fs.error();
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vs.value());
    glAttachShader(program, fs.value());
    glLinkProgram(program);
    glDetachShader(program, vs.value());
    glDetachShader(program, fs.value());
    glDeleteShader(vs.value());
    glDeleteShader(fs.value());
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<usize>(std::max(len, 1)), '\0');
        glGetProgramInfoLog(program, len, nullptr, log.data());
        glDeleteProgram(program);
        return Error{std::format("{} (link): {}", desc.debugName, log)};
    }
    label(GL_PROGRAM, program, desc.debugName);

    GlPipeline p;
    p.program = program;
    glCreateVertexArrays(1, &p.vao);
    label(GL_VERTEX_ARRAY, p.vao, desc.debugName);
    for (usize slot = 0; slot < desc.vertexLayout.buffers.size() && slot < p.strides.size(); ++slot) {
        const auto& b = desc.vertexLayout.buffers[slot];
        p.strides[slot] = b.stride;
        glVertexArrayBindingDivisor(p.vao, static_cast<GLuint>(slot), b.perInstance ? 1 : 0);
    }
    for (const VertexAttribute& a : desc.vertexLayout.attributes) {
        const GlAttribFormat f = toGlAttrib(a.format);
        glEnableVertexArrayAttrib(p.vao, a.location);
        if (f.integer) {
            glVertexArrayAttribIFormat(p.vao, a.location, f.size, f.type, a.offset);
        } else {
            glVertexArrayAttribFormat(p.vao, a.location, f.size, f.type, f.normalized ? GL_TRUE : GL_FALSE, a.offset);
        }
        glVertexArrayAttribBinding(p.vao, a.location, a.bufferSlot);
    }
    p.topology = toGl(desc.topology);
    p.cull = desc.cullMode;
    p.depthTest = desc.depthTest && desc.depthFormat != Format::Unknown;
    p.depthWrite = desc.depthWrite;
    p.depthFunc = toGl(desc.depthCompare);
    p.blend = desc.blend;
    return m_pipelines.create(p);
}

void GlDevice::destroyPipeline(PipelineHandle pipeline) {
    if (GlPipeline* p = m_pipelines.get(pipeline)) {
        glDeleteProgram(p->program);
        glDeleteVertexArrays(1, &p->vao);
        m_pipelines.destroy(pipeline);
        m_state.program = ~0u;
    }
}

// --- Frame ---

TransientAllocation GlDevice::allocateTransient(usize size) {
    const usize offset = (m_ringOffset + m_transientAlignment - 1) & ~(m_transientAlignment - 1);
    if (offset + size > m_ringSlotSize) {
        if (!m_ringOverflowLogged) {
            TE_LOG_ERROR("gl", "Transient ring overflow ({} bytes requested). Increase transientBytesPerFrame.",
                         size);
            m_ringOverflowLogged = true;
        }
        return {};
    }
    m_ringOffset = offset + size;
    const usize absolute = static_cast<usize>(m_frameSlot) * m_ringSlotSize + offset;
    return TransientAllocation{m_ring, static_cast<u32>(absolute), static_cast<u32>(size), m_ringMapped + absolute};
}

void GlDevice::beginFrame() {
    TE_PROFILE_ZONE();
    m_frameSlot = (m_frameSlot + 1) % m_framesInFlight;
    if (GLsync& fence = m_fences[m_frameSlot]) {
        // Wait until the GPU is done reading this slot of the ring (normally instant).
        while (glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1'000'000) == GL_TIMEOUT_EXPIRED) {
        }
        glDeleteSync(fence);
        fence = nullptr;
    }
    m_ringOffset = 0;
    m_state = StateCache{};
}

void GlDevice::endFrame() { m_fences[m_frameSlot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); }

GLuint GlDevice::framebufferFor(TextureHandle color, TextureHandle depth) {
    if (color.isNull() && depth.isNull()) {
        return 0;
    }
    const u64 key = (static_cast<u64>(color.value) << 32) | depth.value;
    if (auto it = m_framebuffers.find(key); it != m_framebuffers.end()) {
        return it->second;
    }
    GLuint fbo = 0;
    glCreateFramebuffers(1, &fbo);
    if (const GlTexture* c = m_textures.get(color)) {
        glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, c->id, 0);
    } else {
        glNamedFramebufferDrawBuffer(fbo, GL_NONE);
    }
    if (const GlTexture* d = m_textures.get(depth)) {
        glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, d->id, 0);
    }
    const GLenum status = glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER);
    TE_ASSERT_MSG(status == GL_FRAMEBUFFER_COMPLETE, "Incomplete framebuffer");
    (void)status;
    m_framebuffers.emplace(key, fbo);
    return fbo;
}

void GlDevice::setDepthMask(bool write) {
    if (m_state.depthWrite != static_cast<int>(write)) {
        glDepthMask(write ? GL_TRUE : GL_FALSE);
        m_state.depthWrite = write;
    }
}

void GlDevice::applyPipelineState(const GlPipeline& p) {
    if (m_state.program != p.program) {
        glUseProgram(p.program);
        glBindVertexArray(p.vao);
        m_state.program = p.program;
    }
    if (m_state.depthTest != static_cast<int>(p.depthTest)) {
        p.depthTest ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        m_state.depthTest = p.depthTest;
    }
    setDepthMask(p.depthWrite);
    if (m_state.depthFunc != p.depthFunc) {
        glDepthFunc(p.depthFunc);
        m_state.depthFunc = p.depthFunc;
    }
    if (m_state.cull != static_cast<int>(p.cull)) {
        if (p.cull == CullMode::None) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glCullFace(p.cull == CullMode::Back ? GL_BACK : GL_FRONT);
        }
        m_state.cull = static_cast<int>(p.cull);
    }
    if (m_state.blend != static_cast<int>(p.blend)) {
        if (p.blend == BlendMode::Opaque) {
            glDisable(GL_BLEND);
        } else {
            glEnable(GL_BLEND);
            if (p.blend == BlendMode::Alpha) {
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            } else {
                glBlendFunc(GL_ONE, GL_ONE);
            }
        }
        m_state.blend = static_cast<int>(p.blend);
    }
}

void GlDevice::submit(const CommandList& list) {
    TE_PROFILE_ZONE();
    const GlPipeline* pipeline = nullptr;
    IndexType indexType = IndexType::U32;
    u32 indexOffset = 0;

    for (const Command& command : list.commands()) {
        std::visit(
            Overloaded{
                [&](const cmd::BeginRenderPass& c) {
                    const RenderPassDesc& d = c.desc;
                    const GLuint fbo = framebufferFor(d.color, d.depth);
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glDisable(GL_SCISSOR_TEST);
                    u32 w = m_backbufferWidth;
                    u32 h = m_backbufferHeight;
                    if (const GlTexture* t = m_textures.get(d.color.isNull() ? d.depth : d.color)) {
                        w = t->desc.width;
                        h = t->desc.height;
                    }
                    glViewport(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h));
                    if (d.colorLoad == LoadOp::Clear) {
                        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                        glClearNamedFramebufferfv(fbo, GL_COLOR, 0, d.clearColor);
                    }
                    if (!d.depth.isNull() && d.depthLoad == LoadOp::Clear) {
                        setDepthMask(true);
                        glClearNamedFramebufferfv(fbo, GL_DEPTH, 0, &d.clearDepth);
                    }
                },
                [&](const cmd::EndRenderPass&) {},
                [&](const cmd::SetViewport& c) { glViewport(c.x, c.y, c.width, c.height); },
                [&](const cmd::BindPipeline& c) {
                    pipeline = m_pipelines.get(c.pipeline);
                    TE_ASSERT(pipeline);
                    if (pipeline) {
                        applyPipelineState(*pipeline);
                    }
                },
                [&](const cmd::BindVertexBuffer& c) {
                    const GlBuffer* b = m_buffers.get(c.buffer);
                    TE_ASSERT(pipeline && b);
                    if (pipeline && b) {
                        glVertexArrayVertexBuffer(pipeline->vao, c.slot, b->id, c.offset,
                                                  static_cast<GLsizei>(pipeline->strides[c.slot]));
                    }
                },
                [&](const cmd::BindIndexBuffer& c) {
                    const GlBuffer* b = m_buffers.get(c.buffer);
                    TE_ASSERT(pipeline && b);
                    if (pipeline && b) {
                        glVertexArrayElementBuffer(pipeline->vao, b->id);
                        indexType = c.type;
                        indexOffset = c.offset;
                    }
                },
                [&](const cmd::BindUniformBuffer& c) {
                    if (const GlBuffer* b = m_buffers.get(c.buffer)) {
                        glBindBufferRange(GL_UNIFORM_BUFFER, bindingIndex(c.group, c.slot), b->id, c.offset, c.size);
                    }
                },
                [&](const cmd::BindStorageBuffer& c) {
                    if (const GlBuffer* b = m_buffers.get(c.buffer)) {
                        glBindBufferRange(GL_SHADER_STORAGE_BUFFER, bindingIndex(c.group, c.slot), b->id, c.offset,
                                          c.size);
                    }
                },
                [&](const cmd::BindTexture& c) {
                    const GLuint unit = bindingIndex(c.group, c.slot);
                    const GlTexture* t = m_textures.get(c.texture);
                    const GlSampler* s = m_samplers.get(c.sampler);
                    glBindTextureUnit(unit, t ? t->id : 0);
                    glBindSampler(unit, s ? s->id : 0);
                },
                [&](const cmd::Draw& c) {
                    if (pipeline) {
                        glDrawArraysInstancedBaseInstance(pipeline->topology, static_cast<GLint>(c.firstVertex),
                                                          static_cast<GLsizei>(c.vertexCount),
                                                          static_cast<GLsizei>(c.instanceCount), c.firstInstance);
                    }
                },
                [&](const cmd::DrawIndexed& c) {
                    if (pipeline) {
                        const usize indexSize = indexType == IndexType::U16 ? 2 : 4;
                        const auto offset = static_cast<uintptr_t>(indexOffset + c.firstIndex * indexSize);
                        glDrawElementsInstancedBaseVertexBaseInstance(
                            pipeline->topology, static_cast<GLsizei>(c.indexCount),
                            indexType == IndexType::U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
                            reinterpret_cast<const void*>(offset), static_cast<GLsizei>(c.instanceCount), c.vertexOffset,
                            c.firstInstance);
                    }
                },
                [&](const cmd::DrawIndexedIndirect& c) {
                    const GlBuffer* b = m_buffers.get(c.buffer);
                    if (pipeline && b && c.drawCount > 0) {
                        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, b->id);
                        glMultiDrawElementsIndirect(pipeline->topology, indexType == IndexType::U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
                                                    reinterpret_cast<const void*>(static_cast<uintptr_t>(c.offset)),
                                                    static_cast<GLsizei>(c.drawCount), static_cast<GLsizei>(c.stride));
                        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
                    }
                },
                [&](const cmd::PushDebugGroup& c) { glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, c.name); },
                [&](const cmd::PopDebugGroup&) { glPopDebugGroup(); },
            },
            command);
    }
    // Leave GL in a neutral state for external renderers (ImGui).
    glBindVertexArray(0);
    glUseProgram(0);
    m_state = StateCache{};
}

} // namespace

Result<std::unique_ptr<rhi::Device>> createDevice(const DeviceDesc& desc) {
    auto device = std::make_unique<GlDevice>();
    if (auto r = device->init(desc); !r) {
        return r.error();
    }
    return std::unique_ptr<rhi::Device>(std::move(device));
}

} // namespace te::rhi::gl
