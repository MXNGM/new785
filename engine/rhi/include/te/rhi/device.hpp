#pragma once

// Device: the only interface the renderer talks to. Backends: rhi_gl (now), rhi_vk (later).
// Frame flow: beginFrame() -> allocateTransient()/submit() ... -> endFrame() -> present.

#include "te/core/result.hpp"
#include "te/rhi/command_list.hpp"
#include "te/rhi/types.hpp"

namespace te::rhi {

class Device {
public:
    virtual ~Device() = default;

    [[nodiscard]] virtual const DeviceInfo& info() const = 0;
    [[nodiscard]] virtual MemoryStats memoryStats() const = 0;

    virtual BufferHandle createBuffer(const BufferDesc& desc) = 0;
    virtual void updateBuffer(BufferHandle buffer, usize offset, const void* data, usize size) = 0;
    virtual void destroyBuffer(BufferHandle buffer) = 0;

    virtual TextureHandle createTexture(const TextureDesc& desc) = 0;
    virtual void updateTexture(TextureHandle texture, u32 mipLevel, const void* data, usize size) = 0;
    virtual void destroyTexture(TextureHandle texture) = 0;

    virtual SamplerHandle createSampler(const SamplerDesc& desc) = 0;
    virtual void destroySampler(SamplerHandle sampler) = 0;

    // Fails with the compiler/linker log on shader errors (used by hot reload).
    virtual Result<PipelineHandle> createPipeline(const PipelineDesc& desc) = 0;
    virtual void destroyPipeline(PipelineHandle pipeline) = 0;

    // Per-frame CPU->GPU memory (uniforms, instance data, debug vertices).
    // Offset is aligned for uniform/storage binding. Valid until the next beginFrame
    // on the same frame slot.
    virtual TransientAllocation allocateTransient(usize size) = 0;

    // Debug/testing: synchronous read of the backbuffer as RGBA8, top row first. Slow.
    [[nodiscard]] virtual std::vector<u8> readBackbuffer(u32 width, u32 height) = 0;

    virtual void setBackbufferSize(u32 width, u32 height) = 0;
    virtual void beginFrame() = 0;
    virtual void submit(const CommandList& commands) = 0;
    virtual void endFrame() = 0;
};

} // namespace te::rhi
