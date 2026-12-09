#pragma once

// OpenGL 4.5 (DSA) implementation of te::rhi::Device.

#include "te/core/result.hpp"
#include "te/rhi/device.hpp"

#include <memory>

namespace te::rhi::gl {

using GlProc = void (*)();
using GlProcLoader = GlProc (*)(const char* name);

struct DeviceDesc {
    GlProcLoader loader = nullptr;
    bool debug = false;
    u32 framesInFlight = 3;
    usize transientBytesPerFrame = 16u << 20; // 16 MB
};

[[nodiscard]] Result<std::unique_ptr<rhi::Device>> createDevice(const DeviceDesc& desc);

} // namespace te::rhi::gl
