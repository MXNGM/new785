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
    return glm::lookAt(glm::vec3(0.f), forward(), glm::vec3(0.f, 1.f, 0.f));
}

glm::mat4 Camera::projection(float aspect) const noexcept {
    // Infinite reversed-Z: depth = near / -z_view  (1 at near plane, -> 0 at infinity).
    const float f = 1.f / std::tan(fovY * 0.5f);
    glm::mat4 p(0.f);
    p[0][0] = f / aspect;
    p[1][1] = f;
    p[2][3] = -1.f;
    p[3][2] = nearZ;
    return p;
}

glm::dvec3 Camera::screenRay(double x, double y, double width, double height) const noexcept {
    const double ndcX = 2.0 * x / width - 1.0;
    const double ndcY = 1.0 - 2.0 * y / height;
    const double t = std::tan(static_cast<double>(fovY) * 0.5);
    const glm::dvec3 f(forward());
    const glm::dvec3 r(right());
    const glm::dvec3 u = glm::cross(r, f);
    return glm::normalize(f + r * (ndcX * t * (width / height)) + u * (ndcY * t));
}

} // namespace te::render
