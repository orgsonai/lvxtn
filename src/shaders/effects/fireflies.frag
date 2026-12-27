#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 闇に舞う蛍
vec3 draw(vec2 p)
{
    float mist = fbm(p * vec2(0.9, 1.9) + vec2(flow * 0.07, 0.0));
    vec3 color = tint(0.6) * mist * mist * smoothstep(0.7, -1.0, p.y) * (0.10 + 0.26 * pulse.x);
    float grass = noise(vec2(p.x * 26.0, 1.0)) * 0.20 + noise(vec2(p.x * 9.0, 4.0)) * 0.14;
    float ground = smoothstep(0.02, -0.02, p.y + 0.98 - grass);
    for (int i = 0; i < 30; ++i) {
        float n = float(i);
        vec2 h = hash2(vec2(n, 21.0));
        float t = flow * (0.10 + 0.10 * h.x) + n * 3.7;
        vec2 at = vec2((h.x - 0.5) * 2.1 * size.x / size.y + 0.30 * sin(t * 1.9) + 0.12 * sin(t * 4.3),
                       (h.y - 0.5) * 1.6 + 0.24 * cos(t * 1.6) + 0.10 * sin(t * 3.9));
        float blink = pow(0.5 + 0.5 * sin(flow * (0.8 + h.y) + n * 2.1), 2.0);
        float bright = blink * (0.18 + 1.25 * level(h.y));
        float d = length(p - at);
        color += tint(h.x * 0.9) * bright * (0.0011 / (d * d + 0.0009) + 0.020 / (d + 0.12));
    }
    return color * (1.0 - 0.93 * ground);
}
