#version 450
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

layout(TE_BINDING(1, 0)) uniform sampler2D uHdr;
layout(std140, TE_BINDING(1, 1)) uniform Present { vec4 psx; } present; // x: levels per channel (0 = off), y: dither
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

// ACES filmic fit (Narkowicz 2015).
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

// PS1 4x4 ordered dither, in pixels of the (low-res) scene target.
float bayer4(ivec2 p) {
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    return m[(p.y & 3) * 4 + (p.x & 3)] / 16.0 - 0.5;
}

void main() {
    vec3 c = linearToSrgb(aces(texture(uHdr, vUv).rgb * 1.2));
    float levels = present.psx.x;
    if (levels > 1.0) {
        ivec2 px = ivec2(vUv * vec2(textureSize(uHdr, 0)));
        c = floor(c * (levels - 1.0) + 0.5 + bayer4(px) * present.psx.y) / (levels - 1.0);
    }
    outColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
