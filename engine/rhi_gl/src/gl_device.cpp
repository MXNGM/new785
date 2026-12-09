#include "te/rhi_gl/gl_device.hpp"

#include "te/core/log.hpp"

#include <glad/gl.h>

namespace te::rhi::gl {
namespace {

void GLAD_API_PTR debugCallback(GLenum /*source*/, GLenum type, GLuint id, GLenum severity, GLsizei /*length*/,
                            const GLchar* message, const void* /*user*/) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
        return;
    }
    if (severity == GL_DEBUG_SEVERITY_HIGH || type == GL_DEBUG_TYPE_ERROR) {
        TE_LOG_ERROR("gl", "[{}] {}", id, message);
    } else {
        TE_LOG_WARN("gl", "[{}] {}", id, message);
    }
}

const char* str(GLenum name) {
    const auto* s = reinterpret_cast<const char*>(glGetString(name));
    return s ? s : "?";
}

} // namespace

Result<std::unique_ptr<Device>> Device::create(const DeviceDesc& desc) {
    const int version = gladLoadGL(reinterpret_cast<GLADloadfunc>(desc.loader));
    if (version == 0) {
        return Error{"Failed to load OpenGL functions"};
    }

    std::unique_ptr<Device> device(new Device());
    DeviceInfo& info = device->m_info;
    info.major = GLAD_VERSION_MAJOR(version);
    info.minor = GLAD_VERSION_MINOR(version);
    info.vendor = str(GL_VENDOR);
    info.renderer = str(GL_RENDERER);
    info.version = str(GL_VERSION);

    if (info.major < 4 || (info.major == 4 && info.minor < 5)) {
        return Error{std::format("OpenGL 4.5 required, driver provides {}.{} ({})", info.major, info.minor,
                                 info.renderer)};
    }

    if (desc.debug) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugCallback, nullptr);
    }

    device->m_hasNvxMemInfo = GLAD_GL_NVX_gpu_memory_info != 0;
    device->m_hasAtiMemInfo = GLAD_GL_ATI_meminfo != 0;
    if (device->m_hasNvxMemInfo) {
        GLint kb = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &kb);
        info.vramTotalKb = kb;
    }

    // Vulkan-style depth range 0..1 (reversed-Z is set up by the renderer in M1).
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);

    TE_LOG_INFO("gl", "{} | {} | GL {}", info.vendor, info.renderer, info.version);
    if (info.vramTotalKb > 0) {
        TE_LOG_INFO("gl", "VRAM total: {} MB", info.vramTotalKb / 1024);
    }
    return device;
}

void Device::beginFrame(i32 width, i32 height, ClearColor c) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
}

i64 Device::vramAvailableKb() const {
    GLint values[4] = {};
    if (m_hasNvxMemInfo) {
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, values);
        return values[0];
    }
    if (m_hasAtiMemInfo) {
        glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, values);
        return values[0];
    }
    return -1;
}

} // namespace te::rhi::gl
