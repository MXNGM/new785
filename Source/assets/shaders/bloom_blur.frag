#version 450
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

// Separable 9-tap Gaussian using bilinear taps (5 fetches).
layout(TE_BINDING(1, 0)) uniform sampler2D uSource;
layout(std140, TE_BINDING(1, 1)) uniform Params { vec4 p; } params; // xy: step in UV
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 d = params.p.xy;
    vec3 c = texture(uSource, vUv).rgb * 0.2270270;
    c += (texture(uSource, vUv + d * 1.3846154).rgb + texture(uSource, vUv - d * 1.3846154).rgb) * 0.3162162;
    c += (texture(uSource, vUv + d * 3.2307692).rgb + texture(uSource, vUv - d * 3.2307692).rgb) * 0.0702703;
    outColor = vec4(c, 1.0);
}
