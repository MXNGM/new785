#pragma once

// Camera with a double-precision world position. Rendering is camera-relative:
// the view matrix contains rotation only; objects are offset by (pos - camera) in double
// and then converted to float, so precision is the same 10 km from the origin as at 0.
// Projection: infinite far plane, reversed-Z, depth 0..1.

#include <glm/glm.hpp>

namespace te::render {

struct Camera {
    glm::dvec3 position{0.0, 2.0, 10.0};
    float yaw = 0.f;   // radians, 0 = looking along -Z, positive turns left
    float pitch = 0.f; // radians, positive looks up
    float fovY = glm::radians(60.f);
    float nearZ = 0.1f;
    float orthoHeight = 0.f; // > 0: orthographic (2D plan view), visible height [m]
    float orthoFar = 20000.f;

    [[nodiscard]] glm::vec3 forward() const noexcept;
    [[nodiscard]] glm::vec3 right() const noexcept;
    [[nodiscard]] glm::mat4 viewRotation() const noexcept;
    [[nodiscard]] glm::mat4 projection(float aspect) const noexcept;
    // World-space unit ray direction through pixel (x, y) of a width x height viewport
    // (origin top-left). The ray starts at `position`.
    [[nodiscard]] glm::dvec3 screenRay(double x, double y, double width, double height) const noexcept;
    // Where that ray starts: `position`, or a point of the view plane in orthographic mode.
    [[nodiscard]] glm::dvec3 screenRayOrigin(double x, double y, double width, double height) const noexcept;
};

} // namespace te::render
