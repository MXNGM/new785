#version 450
#include "common.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aNormal; // packed snorm 10:10:10:2
layout(location = 2) in vec2 aUv;

struct Instance {
    vec4 position; // relative to chunk origin
    vec4 rotation; // quaternion xyzw
    vec3 scale;
    uint color;
};
layout(std430, TE_BINDING(2, 0)) readonly buffer Instances { Instance instances[]; };
layout(std140, TE_BINDING(2, 1)) uniform DrawData { vec4 chunkOrigin; } draw; // camera-relative

// Gouraud lighting and haze per vertex, like the PS1/PS2 did.
layout(location = 0) out vec3 vLight;
layout(location = 1) out float vFog;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec2 vWorld; // xz, exact modulo 1000 m (macro noise periods divide 1000)

vec3 rotate(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

void main() {
    Instance inst = instances[gl_InstanceID];
    vec3 rel = draw.chunkOrigin.xyz + inst.position.xyz + rotate(inst.rotation, aPosition * inst.scale);
    vec3 n = normalize(rotate(inst.rotation, aNormal.xyz / inst.scale));
    vec3 tint = unpackUnorm4x8(inst.color).rgb;
    vLight = tint * tint * vertexLight(n); // instance color is sRGB-ish: approx to linear
    vFog = fogAmount(length(rel));
    vUv = aUv;
    vWorld = frame.gridOrigin.xz + rel.xz;
    gl_Position = psxSnap(frame.viewProj * vec4(rel, 1.0));
}
