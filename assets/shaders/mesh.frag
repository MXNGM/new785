#version 450
#include "common.glsl"

layout(TE_BINDING(1, 0)) uniform sampler2D uAlbedo; // sRGB texture -> linear on sample
layout(std140, TE_BINDING(1, 1)) uniform Material { vec4 baseColor; vec4 params; } material; // params.x: macro

layout(location = 0) in vec3 vLight;
layout(location = 1) in float vFog;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec2 vWorld;
layout(location = 0) out vec4 outColor;

// Two octaves of grey noise in world space (62.5 m and 250 m, both divide 1000 m) break up the tiling:
// darker, greener patches and dry, yellowish ones.
vec3 macroTint(float strength) {
    float n = texture(uMacro, vWorld / 62.5).r * 0.55 + texture(uMacro, vWorld / 250.0 + 0.37).r * 0.45;
    n = sqrt(n); // the texture is sampled as sRGB
    vec3 tint = mix(vec3(0.72, 0.78, 0.70), vec3(1.18, 1.10, 0.88), n);
    return mix(vec3(1.0), tint, strength);
}

void main() {
    vec4 tex = texture(uAlbedo, vUv);
    if (tex.a < 0.5) discard; // cut-out (tree cards)
    vec3 albedo = tex.rgb * material.baseColor.rgb;
    if (material.params.x > 0.0) albedo *= macroTint(material.params.x);
    outColor = vec4(mix(albedo * vLight, frame.skyColor.rgb, vFog), 1.0);
}
