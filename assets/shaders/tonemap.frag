#version 450
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

layout(TE_BINDING(1, 0)) uniform sampler2D uHdr;
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

// ACES filmic fit (Narkowicz 2015).
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

void main() {
    vec3 hdr = texture(uHdr, vUv).rgb;
    outColor = vec4(linearToSrgb(aces(hdr * 1.2)), 1.0);
}
