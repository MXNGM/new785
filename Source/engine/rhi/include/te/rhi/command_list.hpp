#pragma once

// CommandList: renderer records commands, Device::submit() executes them.
// In GL the backend replays them immediately; in Vulkan they map to a VkCommandBuffer.
// Reused every frame (clear() keeps capacity -> no allocations after warm-up).

#include "te/rhi/types.hpp"

#include <variant>
#include <vector>

namespace te::rhi {

namespace cmd {
struct BeginRenderPass { RenderPassDesc desc; };
struct EndRenderPass {};
struct SetViewport { i32 x, y, width, height; };
struct BindPipeline { PipelineHandle pipeline; };
struct BindVertexBuffer { u32 slot; BufferHandle buffer; u32 offset; };
struct BindIndexBuffer { BufferHandle buffer; u32 offset; IndexType type; };
struct BindUniformBuffer { u32 group, slot; BufferHandle buffer; u32 offset, size; };
struct BindStorageBuffer { u32 group, slot; BufferHandle buffer; u32 offset, size; };
struct BindTexture { u32 group, slot; TextureHandle texture; SamplerHandle sampler; };
struct Draw { u32 vertexCount, instanceCount, firstVertex, firstInstance; };
struct DrawIndexed { u32 indexCount, instanceCount, firstIndex; i32 vertexOffset; u32 firstInstance; };
// drawCount commands {indexCount, instanceCount, firstIndex, vertexOffset, firstInstance} (5 x u32) in `buffer` at `offset`.
struct DrawIndexedIndirect { BufferHandle buffer; u32 offset, drawCount, stride; };
struct PushDebugGroup { const char* name; };
struct PopDebugGroup {};
} // namespace cmd

using Command = std::variant<cmd::BeginRenderPass, cmd::EndRenderPass, cmd::SetViewport, cmd::BindPipeline,
                             cmd::BindVertexBuffer, cmd::BindIndexBuffer, cmd::BindUniformBuffer,
                             cmd::BindStorageBuffer, cmd::BindTexture, cmd::Draw, cmd::DrawIndexed, cmd::DrawIndexedIndirect,
                             cmd::PushDebugGroup, cmd::PopDebugGroup>;

class CommandList {
public:
    CommandList() { m_commands.reserve(4096); }

    void clear() noexcept { m_commands.clear(); }
    [[nodiscard]] const std::vector<Command>& commands() const noexcept { return m_commands; }

    void beginRenderPass(const RenderPassDesc& d) { m_commands.emplace_back(cmd::BeginRenderPass{d}); }
    void endRenderPass() { m_commands.emplace_back(cmd::EndRenderPass{}); }
    void setViewport(i32 x, i32 y, i32 w, i32 h) { m_commands.emplace_back(cmd::SetViewport{x, y, w, h}); }
    void bindPipeline(PipelineHandle p) { m_commands.emplace_back(cmd::BindPipeline{p}); }
    void bindVertexBuffer(u32 slot, BufferHandle b, u32 offset = 0) {
        m_commands.emplace_back(cmd::BindVertexBuffer{slot, b, offset});
    }
    void bindIndexBuffer(BufferHandle b, IndexType t, u32 offset = 0) {
        m_commands.emplace_back(cmd::BindIndexBuffer{b, offset, t});
    }
    void bindUniformBuffer(u32 group, u32 slot, BufferHandle b, u32 offset, u32 size) {
        m_commands.emplace_back(cmd::BindUniformBuffer{group, slot, b, offset, size});
    }
    void bindUniformBuffer(u32 group, u32 slot, const TransientAllocation& a) {
        bindUniformBuffer(group, slot, a.buffer, a.offset, a.size);
    }
    void bindStorageBuffer(u32 group, u32 slot, BufferHandle b, u32 offset, u32 size) {
        m_commands.emplace_back(cmd::BindStorageBuffer{group, slot, b, offset, size});
    }
    void bindStorageBuffer(u32 group, u32 slot, const TransientAllocation& a) {
        bindStorageBuffer(group, slot, a.buffer, a.offset, a.size);
    }
    void bindTexture(u32 group, u32 slot, TextureHandle t, SamplerHandle s) {
        m_commands.emplace_back(cmd::BindTexture{group, slot, t, s});
    }
    void draw(u32 vertexCount, u32 instanceCount = 1, u32 firstVertex = 0, u32 firstInstance = 0) {
        m_commands.emplace_back(cmd::Draw{vertexCount, instanceCount, firstVertex, firstInstance});
    }
    void drawIndexed(u32 indexCount, u32 instanceCount = 1, u32 firstIndex = 0, i32 vertexOffset = 0,
                     u32 firstInstance = 0) {
        m_commands.emplace_back(cmd::DrawIndexed{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance});
    }
    // Many indexed draws in one call; the shader sees the command's firstInstance as gl_BaseInstanceARB.
    void drawIndexedIndirect(const TransientAllocation& commands, u32 drawCount) {
        m_commands.emplace_back(cmd::DrawIndexedIndirect{commands.buffer, commands.offset, drawCount, 20});
    }
    void pushDebugGroup(const char* name) { m_commands.emplace_back(cmd::PushDebugGroup{name}); }
    void popDebugGroup() { m_commands.emplace_back(cmd::PopDebugGroup{}); }

private:
    std::vector<Command> m_commands;
};

} // namespace te::rhi
