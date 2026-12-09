#version 450
#include "common.glsl"

// Quad on the world plane y = 0, centered under the camera.
const float kExtent = 2000.0;
layout(location = 0) out vec3 vRelPos;

void main() {
    vec2 c = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0) * kExtent;
    vRelPos = vec3(c.x, -frame.gridOrigin.y, c.y);
    gl_Position = frame.viewProj * vec4(vRelPos, 1.0);
}
