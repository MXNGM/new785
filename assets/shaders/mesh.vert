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

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vRelPos;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUv;

vec3 rotate(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

void main() {
    Instance inst = instances[gl_InstanceID];
    vec3 rel = draw.chunkOrigin.xyz + inst.position.xyz + rotate(inst.rotation, aPosition * inst.scale);
    vNormal = rotate(inst.rotation, aNormal.xyz / inst.scale);
    vUv = aUv;
    vRelPos = rel;
    vColor = unpackUnorm4x8(inst.color);
    gl_Position = frame.viewProj * vec4(rel, 1.0);
}
