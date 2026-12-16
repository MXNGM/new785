#version 450
#include "common.glsl"

layout(location = 0) in vec3 vRelPos;
layout(location = 0) out vec4 outColor;

float gridLine(vec2 p, float spacing) {
    vec2 g = abs(fract(p / spacing - 0.5) - 0.5) / fwidth(p / spacing);
    return 1.0 - clamp(min(g.x, g.y), 0.0, 1.0);
}

void main() {
    vec2 world = frame.gridOrigin.xz + vRelPos.xz; // only needs to be exact modulo 1000 m
    float dist = length(vRelPos);
    float a = gridLine(world, 1.0) * 0.25 + gridLine(world, 10.0) * 0.45 + gridLine(world, 100.0) * 0.6;
    a *= 1.0 - smoothstep(200.0, 1500.0, dist);
    if (a <= 0.001) discard;
    outColor = vec4(vec3(0.08), a);
}
