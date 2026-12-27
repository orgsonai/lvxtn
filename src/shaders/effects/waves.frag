#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 重なってうねる線
vec3 draw(vec2 p)
{
    vec3 color = tint(p.y * 0.4) * 0.035;
    for (int i = 0; i < 9; ++i) {
        float n = float(i) / 8.0;
        float v = level(n * 0.9);
        float y = sin(p.x * (1.1 + n * 1.3) + flow * (0.7 + n * 0.5) + n * 5.0) * (0.16 + 0.42 * v)
                + sin(p.x * (2.7 - n) - flow * (0.9 - n * 0.4) + n * 9.0) * (0.05 + 0.20 * v)
                + (n - 0.5) * 0.7;
        float thin = 0.0035 + 0.007 * v;
        color += tint(n * 1.6 + p.x * 0.12) * glow(p.y - y, thin) * (0.25 + 0.75 * v);
        color += tint(n * 1.6) * smoothstep(0.0, -0.9, p.y - y) * smoothstep(-0.9, 0.0, p.y - y) * 0.06;
    }
    return color;
}
