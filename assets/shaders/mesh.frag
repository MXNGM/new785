#version 450
#include "common.glsl"

layout(TE_BINDING(1, 0)) uniform sampler2D uAlbedo; // sRGB texture -> linear on sample
layout(std140, TE_BINDING(1, 1)) uniform Material { vec4 baseColor; } material;

layout(location = 0) in vec3 vLight;
layout(location = 1) in float vFog;
layout(location = 2) in vec2 vUv;
layout(location = 3) noperspective in vec2 vUvAffine;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 tex = texture(uAlbedo, mix(vUv, vUvAffine, frame.psx.z));
    if (tex.a < 0.5) discard;
    vec3 lit = tex.rgb * material.baseColor.rgb * vLight;
    outColor = vec4(mix(lit, frame.skyColor.rgb, vFog), 1.0);
}
