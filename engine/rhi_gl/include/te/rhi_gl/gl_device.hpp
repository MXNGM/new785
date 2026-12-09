#pragma once

// Minimal OpenGL 4.5 device for M0: loads GL, hooks KHR_debug into the log,
// clears the backbuffer, reports GPU info and VRAM. Grows into the RHI backend in M1.

#include "te/core/result.hpp"
#include "te/core/types.hpp"

#include <memory>
#include <string>

namespace te::rhi::gl {

using GlProc = void (*)();
using GlProcLoader = GlProc (*)(const char* name);

struct DeviceDesc {
    GlProcLoader loader = nullptr;
    bool debug = false;
};

struct DeviceInfo {
    std::string vendor;
    std::string renderer;
    std::string version;
    i32 major = 0;
    i32 minor = 0;
    i64 vramTotalKb = -1; // -1 = unknown (no NVX/ATI meminfo extension)
};

struct ClearColor {
    f32 r = 0.f, g = 0.f, b = 0.f, a = 1.f;
};

class Device {
public:
    [[nodiscard]] static Result<std::unique_ptr<Device>> create(const DeviceDesc& desc);

    void beginFrame(i32 width, i32 height, ClearColor clear);

    [[nodiscard]] const DeviceInfo& info() const noexcept { return m_info; }
    // Currently free VRAM in KB, or -1 if the driver does not report it.
    [[nodiscard]] i64 vramAvailableKb() const;

private:
    Device() = default;
    DeviceInfo m_info;
    bool m_hasNvxMemInfo = false;
    bool m_hasAtiMemInfo = false;
};

} // namespace te::rhi::gl
