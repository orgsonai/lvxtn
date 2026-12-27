#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 奥から手前へ重なる、なめらかなうねり
vec3 draw(vec2 p)
{
    vec3 color = mix(tint(0.1) * 0.05, tint(0.7) * 0.30, smoothstep(-0.6, 1.1, p.y)) * (0.7 + 0.5 * pulse.x);
    for (int i = 0; i < 7; ++i) {
        float n = float(i) / 6.0;
        float v = level(0.85 - n * 0.8);
        float x = p.x * (0.75 + 0.25 * n) + n * 3.1;
        float t = flow * (0.35 + 0.35 * n);
        float swell = 0.07 + 0.20 * v;
        float y = 0.62 - n * 1.25 + swell * (sin(x * 1.6 + t) + 0.45 * sin(x * 2.9 - t * 1.3 + n * 4.0));
        float slope = swell * (1.6 * cos(x * 1.6 + t) + 1.3 * cos(x * 2.9 - t * 1.3 + n * 4.0));
        float deep = y - p.y;                                // 波の表面からの深さ
        float body = smoothstep(-0.006, 0.010, deep);
        vec3 water = tint(0.15 + n * 0.75 + 0.10 * slope);
        float light = 0.10 + 0.30 * exp(-max(deep, 0.0) * 3.2) * (0.7 + 0.9 * v);
        light += 0.32 * exp(-max(deep, 0.0) * 11.0) * smoothstep(-0.9, 0.9, slope) * (0.5 + v); // 斜面に当たる光
        color = mix(color, water * light, body * 0.90);
        color += water * exp(-abs(deep) * 26.0) * (0.05 + 0.20 * v);
    }
    return color;
}
