#version 450
#include "common.glsl"

// Fullscreen triangle; vDir is the view ray in world orientation (camera-relative).
layout(location = 0) out vec3 vDir;

void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vec4 viewPos = inverse(frame.proj) * vec4(p, 0.5, 1.0);
    vDir = transpose(mat3(frame.view)) * (viewPos.xyz / viewPos.w);
    gl_Position = vec4(p, 0.0, 1.0);
}
