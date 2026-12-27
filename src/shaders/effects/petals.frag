#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 花のように開く線
vec3 draw(vec2 p)
{
    float r = length(p);
    float a = atan(p.y, p.x);
    vec3 color = tint(0.3) * exp(-r * 3.0) * (0.07 + 0.55 * pulse.w);
    for (int i = 0; i < 12; ++i) {
        float n = float(i) / 11.0;
        float v = level(n);
        float around = a + flow * 0.10 * (1.0 - 2.0 * mod(float(i), 2.0)) + n * 1.9;
        float petal = 0.5 + 0.5 * cos(around * 6.0);
        float reach = 0.10 + n * 0.80 + (0.05 + 0.27 * v) * (petal * 1.5 - 0.5) + 0.03 * sin(around * 12.0 + flow);
        float line = (r - reach) / sqrt(1.0 + pow((0.05 + 0.27 * v) * 4.5 * sin(around * 6.0) / max(r, 0.05), 2.0));
        color += tint(n * 1.7) * (glow(line, 0.0032) * 0.42 + smoothstep(0.0, -0.22, line) * smoothstep(-0.30, -0.05, line) * 0.10) * (0.22 + 1.2 * v);
    }
    return color;
}
