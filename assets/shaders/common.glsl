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
    vec4 fog;          // x: haze density [1/m]
    vec4 psx;          // x, y: vertex snap grid in pixels (0 = off)
    vec4 groundColor;  // ambient from below
    vec4 zenithColor;  // sky gradient top; skyColor is the horizon haze
    vec4 spotPos[4];   // xyz camera-relative, w: range [m] (0 = off)
    vec4 spotDir[4];   // xyz direction, w: cos of the cone half angle
    vec4 spotColor[4];
} frame;

// Headlamp cones lighting the world (per pixel; rel = position relative to the camera).
vec3 spotLight(vec3 rel, vec3 n) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        float range = frame.spotPos[i].w;
        if (range <= 0.0) continue;
        vec3 d = rel - frame.spotPos[i].xyz;
        float dist = length(d);
        if (dist > range || dist < 0.01) continue;
        vec3 l = d / dist;
        float cone = smoothstep(frame.spotDir[i].w, mix(frame.spotDir[i].w, 1.0, 0.5), dot(l, frame.spotDir[i].xyz));
        float fall = 1.0 - dist / range;
        sum += frame.spotColor[i].rgb * cone * fall * fall * max(dot(n, -l), 0.0);
    }
    return sum;
}

layout(TE_BINDING(0, 1)) uniform sampler2D uMacro; // world-space grey noise (ground variation)

float fogAmount(float distance) { return clamp(1.0 - exp(-distance * frame.fog.x), 0.0, 1.0); }

vec3 applyFog(vec3 color, float distance) { return mix(color, frame.skyColor.rgb, fogAmount(distance)); }

// PS1/PS2-style lighting, evaluated per vertex (Gouraud): warm sun, sky ambient from above, bounce from below.
vec3 vertexLight(vec3 n) {
    float ndl = max(dot(n, frame.sunDirection.xyz), 0.0);
    float up = 0.5 + 0.5 * n.y;
    return frame.sunColor.rgb * ndl + mix(frame.groundColor.rgb, frame.ambientColor.rgb, up);
}

// PS1 GTE: screen positions are whole pixels, so vertices wobble as the camera moves.
vec4 psxSnap(vec4 clip) {
    if (frame.psx.x <= 0.0 || clip.w <= 0.0) return clip;
    vec2 grid = frame.psx.xy * 0.5;
    vec2 ndc = floor(clip.xy / clip.w * grid + 0.5) / grid;
    return vec4(ndc * clip.w, clip.zw);
}
