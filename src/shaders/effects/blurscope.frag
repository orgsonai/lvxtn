#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 波の形と、にじんで消える名残
float point(float i)
{
    float n = clamp(i, 0.0, 63.0);
    float x = mod(n, 16.0) / 15.0;
    return n < 16.0 ? spread(wave0, x) : n < 32.0 ? spread(wave1, x) : n < 48.0 ? spread(wave2, x) : spread(wave3, x);
}

vec3 draw(vec2 p)
{
    float wide = size.x / size.y;
    float x = p.x / wide * 0.5 + 0.5;
    float i = floor(x * 63.0);
    float f = fract(x * 63.0);
    float a = point(i - 1.0), b = point(i), c = point(i + 1.0), d = point(i + 2.0);
    // 点の間を、折れずにつなぐ
    float y = b + 0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
    float slope = 0.5 * (c - a + f * (2.0 * (2.0 * a - 5.0 * b + 4.0 * c - d) + 3.0 * f * (3.0 * (b - c) + d - a)));
    y *= 0.62;
    slope *= 0.62 * 63.0 / (2.0 * wide);
    float away = abs(p.y - y) / sqrt(1.0 + slope * slope);
    float left = 0.0;
    for (int k = -2; k <= 2; ++k)
        left += spread(haze, x + float(k) * 0.035) * 0.2;
    float smoke = fbm(vec2(p.x * 1.6, p.y * 2.4 - flow * 0.5)) * 0.7 + 0.55;
    float wideness = 0.05 + 0.55 * left;
    vec3 color = tint(0.1 + 0.35 * abs(p.y)) * exp(-p.y * p.y / (wideness * wideness)) * left * smoke * 0.42;
    color += tint(0.25) * exp(-away * 9.0) * 0.34;
    color += tint(0.35) * exp(-away * 28.0) * 0.46;
    color += mix(tint(0.35), vec3(1.0), 0.5) * smoothstep(0.016, 0.002, away) * 0.45;
    return color * smoothstep(1.0, 0.86, abs(p.x) / wide);
}
