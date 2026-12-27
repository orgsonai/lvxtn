#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 水に流した墨の模様
vec3 draw(vec2 p)
{
    vec2 q = p * 1.15;
    float t = flow * 0.17;
    for (int i = 1; i < 6; ++i) {
        float n = float(i);
        q += vec2(0.52 / n * sin(n * 1.25 * q.y + t + 0.3 * n), 0.46 / n * cos(n * 1.35 * q.x - t * 0.9 + 1.7 * n));
    }
    float field = q.x * 0.8 + q.y * 0.6 + fbm(q * 0.8) * 0.5;
    float lanes = field * 3.2;
    float lane = floor(lanes);
    float f = fract(lanes);
    float v = level(hash(vec2(lane, 8.0)));
    float edge = smoothstep(0.0, 0.10, f) * smoothstep(1.0, 0.90, f);
    vec3 color = tint(lane * 0.31) * edge * (0.07 + 0.95 * v * v + 0.12 * pulse.w) * (0.55 + 0.45 * f);
    color += tint(lane * 0.31 + 0.4) * (1.0 - edge) * (0.05 + 0.35 * v);
    return color;
}
