#version 450
#include "common.glsl"

layout(TE_BINDING(1, 0)) uniform sampler2D uAlbedo; // sRGB texture -> linear on sample
layout(std140, TE_BINDING(1, 1)) uniform Material { vec4 baseColor; vec4 params; } material; // params.x: macro

layout(location = 0) in vec3 vLight;
layout(location = 1) in float vFog;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec2 vWorld;
layout(location = 4) in float vAlpha;
layout(location = 5) in vec3 vRel;
layout(location = 6) in vec3 vNormal;
layout(location = 7) in vec3 vTint;
layout(location = 0) out vec4 outColor;

// Two octaves of grey noise in world space (62.5 m and 250 m, both divide 1000 m) break up the tiling:
// darker, greener patches and dry, yellowish ones.
vec3 macroTint(float strength) {
    float n = texture(uMacro, vWorld / 62.5).r * 0.55 + texture(uMacro, vWorld / 250.0 + 0.37).r * 0.45;
    n = sqrt(n); // the texture is sampled as sRGB
    vec3 tint = mix(vec3(0.72, 0.78, 0.70), vec3(1.18, 1.10, 0.88), n);
    return mix(vec3(1.0), tint, strength);
}

// Ground: a second, larger and turned copy of the texture blended in by noise hides the 4 m repeat.
vec4 untiled(vec2 uv) {
    vec4 a = texture(uAlbedo, uv);
    vec4 b = texture(uAlbedo, vec2(vWorld.y, -vWorld.x) * 0.1 + 0.31); // 10 m, turned 90 deg; 1000 m / 10 m is whole
    float m = smoothstep(0.3, 0.7, sqrt(texture(uMacro, vWorld / 31.25 + 0.71).r));
    return mix(a, b, m);
}

void main() {
    if (vAlpha < 0.99) {
        const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
        ivec2 p = ivec2(gl_FragCoord.xy) & 3;
        if (vAlpha * 16.0 <= bayer[p.y * 4 + p.x] + 0.5) discard;
    }
    vec4 tex = material.params.x > 0.0 ? untiled(vUv) : texture(uAlbedo, vUv);
    if (tex.a < 0.5) discard; // cut-out (tree cards)
    vec3 albedo = tex.rgb * material.baseColor.rgb;
    if (material.params.x > 0.0) albedo *= macroTint(material.params.x);
    bool glow = material.params.y > 0.0;
    float peak = max(max(albedo.r, albedo.g), albedo.b);
    vec3 lit = glow ? (peak > 0.02 ? albedo / peak : vec3(1.0)) * 1.6 : albedo * (vLight + vTint * spotLight(vRel, normalize(vNormal)));
    outColor = vec4(mix(lit, frame.skyColor.rgb, glow ? 0.0 : vFog), 1.0);
}
