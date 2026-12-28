#version 450
#include "common.glsl"

// Quad 1 m below the world plane y = 0 (under all ground, also the surrounding grass at -0.3 m), centered under the camera.
const float kExtent = 2000.0;
layout(location = 0) out vec3 vRelPos;

void main() {
    vec2 c = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0) * kExtent;
    vRelPos = vec3(c.x, -1.0 - frame.gridOrigin.w - frame.gridOrigin.y, c.y);
    gl_Position = frame.viewProj * vec4(vRelPos, 1.0);
}
