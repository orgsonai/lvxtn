#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 夜の静かな水面に広がる、光の輪
vec3 draw(vec2 p)
{
    // 奥ほど寝かせて、水面を斜めに見る
    float horizon = 0.62;
    float away = 1.0 / max(horizon + 0.18 - p.y, 0.05);
    vec2 water = vec2(p.x * away, away * 1.5);
    float near = smoothstep(horizon, -0.9, p.y);
    vec3 color = mix(vec3(0.010, 0.016, 0.034), tint(0.35) * 0.10, near * 0.6);
    // 水平線の上の、わずかな明かり
    color += tint(0.6) * exp(-abs(p.y - horizon) * 9.0) * (0.10 + 0.22 * pulse.x);
    float light = 0.0;
    vec3 rings = vec3(0.0);
    for (int i = 0; i < 9; ++i) {
        float n = float(i);
        float time = flow * 0.26 + n / 9.0;
        float age = fract(time);
        vec2 h = hash2(vec2(n * 1.7, floor(time)));
        float depth = 1.15 + 1.9 * h.y;
        vec2 centre = vec2((h.x - 0.5) * 2.2 * depth * size.x / size.y * 0.8, depth * 1.5);
        float d = length((water - centre) * vec2(1.0, 1.0)) - age * 2.3;
        float v = level(n / 9.0);
        float wave = cos(d * 15.0) * 0.5 + 0.5;
        float ring = pow(wave, 5.0) * exp(-d * d * 7.0) * pow(1.0 - age, 1.4) * smoothstep(0.0, 0.05, age);
        rings += tint(h.x * 0.8 + 0.2) * ring * (0.16 + 1.15 * v);
        light += exp(-dot(water - centre, water - centre) * 14.0) * exp(-age * 12.0) * (0.3 + v);
    }
    float below = smoothstep(horizon, horizon - 0.10, p.y);
    return color + (rings + mix(tint(0.4), vec3(1.0), 0.6) * light) * below;
}
