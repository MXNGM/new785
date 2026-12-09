// Shared declarations. Bindings use TE_BINDING(group, slot): in GL a flat index
// group*8+slot, in Vulkan later "set = group, binding = slot".
#define TE_BINDING(g, s) binding = ((g) * 8 + (s))

layout(std140, TE_BINDING(0, 0)) uniform FrameConstants {
    mat4 viewProj;
    mat4 view;
    mat4 proj;
    vec4 gridOrigin;   // xz: camera xz mod 1000 m, y: camera height
    vec4 sunDirection; // towards the sun
    vec4 sunColor;
    vec4 ambientColor;
    vec4 skyColor;
    vec4 fog;          // x: density
} frame;

vec3 applyFog(vec3 color, float distance) {
    float f = 1.0 - exp(-distance * frame.fog.x);
    return mix(color, frame.skyColor.rgb, clamp(f, 0.0, 1.0));
}
