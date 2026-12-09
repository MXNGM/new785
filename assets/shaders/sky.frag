#version 450
#include "common.glsl"

layout(TE_BINDING(0, 2)) uniform sampler2D uSky; // equirectangular, top row = zenith (frame.psx.z = 1)

layout(location = 0) in vec3 vDir;
layout(location = 0) out vec4 outColor;

const float kPi = 3.14159265;

void main() {
    vec3 d = normalize(vDir);
    vec3 sky;
    if (frame.psx.z > 0.5) {
        float u = atan(d.x, d.z) / (2.0 * kPi) + 0.5 - frame.psx.w;
        float v = acos(clamp(max(d.y, 0.004), -1.0, 1.0)) / kPi;
        sky = textureLod(uSky, vec2(u, v), 0.0).rgb * 1.35;
        sky = mix(sky, frame.skyColor.rgb * 1.35, smoothstep(0.0, -0.08, d.y));
    } else {
        float h = clamp(d.y, 0.0, 1.0);
        sky = mix(frame.skyColor.rgb, frame.zenithColor.rgb, pow(h, 0.45));
    }
    float sun = max(dot(d, frame.sunDirection.xyz), 0.0);
    float glow = frame.psx.z > 0.5 ? 0.35 : 1.0;
    sky += frame.sunColor.rgb * glow * (pow(sun, 8.0) * 0.18 + pow(sun, 600.0) * 2.0);
    outColor = vec4(sky, 1.0);
}
