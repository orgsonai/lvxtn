#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 空に垂れる光の幕
vec3 draw(vec2 p)
{
    vec3 color = mix(vec3(0.010, 0.014, 0.030), tint(0.2) * 0.05, 0.5 - 0.5 * p.y);
    vec2 cell = floor(p * 60.0);
    float star = hash(cell);
    color += step(0.994, star) * smoothstep(0.45, 0.0, length(fract(p * 60.0) - 0.5)) * (0.25 + 0.6 * pulse.z);
    for (int i = 0; i < 5; ++i) {
        float n = float(i) / 4.0;
        float v = level(0.06 + n * 0.8);
        float x = p.x * (0.7 + n * 0.35) + n * 4.3;
        float line = (fbm(vec2(x * 0.8 + flow * 0.10, flow * 0.13 + n * 9.0)) - 0.5) * 1.7 + n * 0.45 - 0.35;
        float y = p.y - line;
        float folds = 0.45 + 0.55 * noise(vec2(x * 11.0 + fbm(vec2(x * 2.0, flow * 0.2)) * 7.0, flow * 0.35 + n * 3.0));
        float curtain = smoothstep(-0.05, 0.03, y) * exp(-max(y, 0.0) * (2.9 - 1.6 * v)) * folds;
        color += mix(tint(n * 0.8), tint(n * 0.8 + 0.9), clamp(y * 1.3, 0.0, 1.0)) * curtain * (0.10 + 0.85 * v);
    }
    return color;
}
