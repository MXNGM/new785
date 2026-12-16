#version 450
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

layout(TE_BINDING(1, 0)) uniform sampler2D uHdr;
layout(TE_BINDING(1, 2)) uniform sampler2D uBloom;
// psx: x levels (0 = off), y dither, z saturation, w exposure; grade: x bloom strength, y warmth, z FXAA (1 = on)
// sun: xy screen uv of the sun, z ray strength (0 = off), w aspect; sunColor: rgb
layout(std140, TE_BINDING(1, 1)) uniform Present { vec4 psx; vec4 grade; vec4 sun; vec4 sunColor; } present;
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

vec3 shade(vec2 uv) {
    vec3 hdr = texture(uHdr, uv).rgb + texture(uBloom, uv).rgb * present.grade.x;
    hdr *= present.psx.w;
    float luma = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
    hdr = mix(vec3(luma), hdr, present.psx.z);
    // Warm highlights, slightly cool shadows (mid-2000s grade).
    float k = present.grade.y * smoothstep(0.0, 1.0, luma);
    hdr *= mix(vec3(1.0 - 0.06 * present.grade.y, 1.0, 1.0 + 0.08 * present.grade.y), vec3(1.0 + 0.12 * k, 1.0 + 0.03 * k, 1.0 - 0.10 * k), clamp(luma * 2.0, 0.0, 1.0));
    return linearToSrgb(aces(hdr));
}

float lumaOf(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// FXAA (Lottes, console-style): blend along the local edge found from four diagonal neighbours.
vec3 fxaa(vec2 uv) {
    vec2 px = 1.0 / vec2(textureSize(uHdr, 0));
    vec3 rgbM = shade(uv);
    float lNW = lumaOf(shade(uv + vec2(-1.0, -1.0) * px)), lNE = lumaOf(shade(uv + vec2(1.0, -1.0) * px));
    float lSW = lumaOf(shade(uv + vec2(-1.0, 1.0) * px)), lSE = lumaOf(shade(uv + vec2(1.0, 1.0) * px));
    float lM = lumaOf(rgbM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) return rgbM;
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.125, 1.0 / 128.0);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), vec2(-8.0), vec2(8.0)) * px;
    vec3 a = 0.5 * (shade(uv + dir * (1.0 / 3.0 - 0.5)) + shade(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (shade(uv - dir * 0.5) + shade(uv + dir * 0.5));
    float lB = lumaOf(b);
    return (lB < lMin || lB > lMax) ? a : b;
}

// Light shafts: glow (bloom) gathered along the ray towards the sun, strongest near the sun's disc.
vec3 sunRays(vec2 uv) {
    if (present.sun.z <= 0.0) return vec3(0.0);
    const int kSteps = 28;
    vec2 delta = (present.sun.xy - uv) / float(kSteps);
    vec2 p = uv;
    float decay = 1.0, sum = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        p += delta;
        vec2 off = (p - present.sun.xy) * vec2(present.sun.w, 1.0);
        float near = exp(-dot(off, off) * 6.0);
        vec3 g = texture(uBloom, p).rgb;
        sum += dot(g, vec3(0.2126, 0.7152, 0.0722)) * near * decay;
        decay *= 0.96;
    }
    vec2 o = (uv - present.sun.xy) * vec2(present.sun.w, 1.0);
    float falloff = exp(-dot(o, o) * 1.6);
    return present.sunColor.rgb * sum / float(kSteps) * falloff * present.sun.z * 5.0;
}

void main() {
    vec3 c = present.grade.z > 0.5 ? fxaa(vUv) : shade(vUv);
    vec3 rays = sunRays(vUv) * present.psx.w;
    c = 1.0 - (1.0 - c) * exp(-rays);
    float levels = present.psx.x;
    if (levels > 1.0) {
        ivec2 px = ivec2(vUv * vec2(textureSize(uHdr, 0)));
        c = floor(c * (levels - 1.0) + 0.5 + bayer4(px) * present.psx.y) / (levels - 1.0);
    }
    outColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
