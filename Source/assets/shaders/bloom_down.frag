#version 450
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

// Bright pass into the quarter-resolution bloom target: 4 bilinear taps cover a 4x4 block.
layout(TE_BINDING(1, 0)) uniform sampler2D uSource;
layout(std140, TE_BINDING(1, 1)) uniform Params { vec4 p; } params; // xy: source texel, z: threshold
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 t = params.p.xy;
    vec3 c = texture(uSource, vUv + vec2(-t.x, -t.y)).rgb + texture(uSource, vUv + vec2(t.x, -t.y)).rgb +
             texture(uSource, vUv + vec2(-t.x, t.y)).rgb + texture(uSource, vUv + vec2(t.x, t.y)).rgb;
    c *= 0.25;
    float luma = max(max(c.r, c.g), c.b);
    float knee = params.p.z * 0.5;
    float soft = clamp(luma - params.p.z + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    float w = max(soft, luma - params.p.z) / max(luma, 1e-4);
    outColor = vec4(c * w, 1.0);
}
