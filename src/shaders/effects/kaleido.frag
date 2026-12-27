#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 折り重なる万華鏡
vec3 draw(vec2 p)
{
    p *= 1.05 - 0.10 * pulse.w;
    float r = length(p);
    float a = atan(p.y, p.x) + flow * 0.08;
    float part = PI / 5.0;
    a = abs(mod(a, 2.0 * part) - part);
    vec2 q = r * vec2(cos(a), sin(a));
    vec3 color = vec3(0.0);
    float scale = 1.0;
    for (int i = 0; i < 5; ++i) {
        float n = float(i) / 4.0;
        float v = level(n * 0.85 + 0.05);
        q = abs(q) - vec2(0.42 + 0.12 * sin(flow * 0.21 + n), 0.20 + 0.10 * cos(flow * 0.17 + n * 2.0));
        q = turn(flow * 0.09 + n * 0.9) * q * 1.35;
        scale *= 1.35;
        float line = min(abs(q.x), abs(q.y)) / scale;
        float circle = abs(length(q) - 0.45 - 0.25 * v) / scale;
        color += tint(n * 1.4 + r * 0.5) * (glow(line, 0.0028) * 0.22 + glow(circle, 0.0045) * 0.42) * (0.25 + 1.5 * v);
    }
    return color * smoothstep(1.9, 0.2, r) + tint(0.2) * exp(-r * 6.0) * pulse.w * 0.5;
}
