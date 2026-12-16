#include "te/render/camera.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace te::render {

glm::vec3 Camera::forward() const noexcept {
    const float cp = std::cos(pitch);
    return {-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

glm::vec3 Camera::right() const noexcept { return {std::cos(yaw), 0.f, -std::sin(yaw)}; }

glm::mat4 Camera::viewRotation() const noexcept {
    // Looking straight down (plan view): "up" on the screen is the heading.
    const glm::vec3 up = std::abs(std::cos(pitch)) < 0.05f ? glm::vec3(-std::sin(yaw), 0.f, -std::cos(yaw))
                                                           : glm::vec3(0.f, 1.f, 0.f);
    return glm::lookAt(glm::vec3(0.f), forward(), up);
}

glm::mat4 Camera::projection(float aspect) const noexcept {
    if (orthoHeight > 0.f) {
        // Reversed-Z orthographic: depth 1 at nearZ, 0 at orthoFar.
        glm::mat4 p(0.f);
        p[0][0] = 2.f / (orthoHeight * aspect);
        p[1][1] = 2.f / orthoHeight;
        p[2][2] = 1.f / (orthoFar - nearZ);
        p[3][2] = orthoFar / (orthoFar - nearZ);
        p[3][3] = 1.f;
        return p;
    }
    // Infinite reversed-Z: depth = near / -z_view  (1 at near plane, -> 0 at infinity).
    const float f = 1.f / std::tan(fovY * 0.5f);
    glm::mat4 p(0.f);
    p[0][0] = f / aspect;
    p[1][1] = f;
    p[2][3] = -1.f;
    p[3][2] = nearZ;
    return p;
}

glm::dvec3 Camera::screenRayOrigin(double x, double y, double width, double height) const noexcept {
    if (orthoHeight <= 0.f) return position;
    const double ndcX = 2.0 * x / width - 1.0;
    const double ndcY = 1.0 - 2.0 * y / height;
    const glm::mat4 inv = glm::inverse(viewRotation());
    const glm::dvec3 r(inv * glm::vec4(1.f, 0.f, 0.f, 0.f));
    const glm::dvec3 u(inv * glm::vec4(0.f, 1.f, 0.f, 0.f));
    const double half = orthoHeight * 0.5;
    return position + r * (ndcX * half * (width / height)) + u * (ndcY * half);
}

glm::dvec3 Camera::screenRay(double x, double y, double width, double height) const noexcept {
    if (orthoHeight > 0.f) return glm::dvec3(forward());
    const double ndcX = 2.0 * x / width - 1.0;
    const double ndcY = 1.0 - 2.0 * y / height;
    const double t = std::tan(static_cast<double>(fovY) * 0.5);
    const glm::dvec3 f(forward());
    const glm::dvec3 r(right());
    const glm::dvec3 u = glm::cross(r, f);
    return glm::normalize(f + r * (ndcX * t * (width / height)) + u * (ndcY * t));
}

} // namespace te::render
