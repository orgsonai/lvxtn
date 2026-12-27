#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 輪の外へ伸びる音
vec3 draw(vec2 p)
{
    p = turn(flow * 0.12) * p;
    float r = length(p);
    float a = abs(atan(p.x, p.y)) / PI;
    float count = 72.0;
    float cell = (floor(a * count) + 0.5) / count;
    float v = level(cell);
    float base = 0.42 + 0.05 * pulse.w + 0.03 * pulse.x;
    float spoke = smoothstep(0.42, 0.28, abs(fract(a * count) - 0.5));
    float out1 = spoke * smoothstep(base + 0.02 + v * 0.5, base + v * 0.5, r) * step(base, r);
    float in1 = spoke * smoothstep(base - 0.03 - v * 0.16, base - 0.01 - v * 0.16, r) * step(r, base - 0.02) * 0.45;
    float smoothV = level(a);
    vec3 color = tint(a * 1.5) * (out1 * 1.1 + in1);
    color += tint(a * 1.5 + 0.3) * glow(r - base, 0.006) * 0.35;
    color += tint(0.5 + r) * glow(r - base - 0.62 * smoothV - 0.06, 0.004) * 0.22;
    color += tint(1.0) * exp(-r * r * 9.0) * (0.12 + 0.75 * pulse.w);
    return color;
}
