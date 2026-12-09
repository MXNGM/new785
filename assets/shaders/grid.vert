#version 450
#include "common.glsl"

// Quad 0.3 m below the world plane y = 0 (under the ground, so it never z-fights), centered under the camera.
const float kExtent = 2000.0;
layout(location = 0) out vec3 vRelPos;

void main() {
    vec2 c = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0) * kExtent;
    vRelPos = vec3(c.x, -0.3 - frame.gridOrigin.y, c.y);
    gl_Position = frame.viewProj * vec4(vRelPos, 1.0);
}
