#version 450
#include "common.glsl"

layout(TE_BINDING(1, 0)) uniform sampler2D uAlbedo; // sRGB texture -> linear on sample
layout(std140, TE_BINDING(1, 1)) uniform Material { vec4 baseColor; } material;

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vRelPos;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 n = normalize(vNormal);
    float ndl = max(dot(n, frame.sunDirection.xyz), 0.0);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 tint = vColor.rgb * vColor.rgb; // instance color is sRGB-ish: approx to linear
    vec4 tex = texture(uAlbedo, vUv);
    if (tex.a < 0.5) discard; // cut-out (tree cards)
    vec3 albedo = tex.rgb * material.baseColor.rgb * tint;
    vec3 lit = albedo * (frame.sunColor.rgb * ndl + frame.ambientColor.rgb * hemi);
    outColor = vec4(applyFog(lit, length(vRelPos)), 1.0);
}
