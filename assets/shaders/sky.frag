#version 450
#include "common.glsl"

layout(location = 0) in vec3 vDir;
layout(location = 0) out vec4 outColor;

// Soft gradient: warm haze at the horizon (same colour as the fog), blue at the zenith, a glow around the sun.
void main() {
    vec3 d = normalize(vDir);
    float h = clamp(d.y, 0.0, 1.0);
    vec3 sky = mix(frame.skyColor.rgb, frame.zenithColor.rgb, pow(h, 0.45));
    float sun = max(dot(d, frame.sunDirection.xyz), 0.0);
    sky += frame.sunColor.rgb * (pow(sun, 8.0) * 0.18 + pow(sun, 600.0) * 2.0);
    outColor = vec4(sky, 1.0);
}
