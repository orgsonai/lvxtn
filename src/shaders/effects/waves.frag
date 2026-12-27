#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 透き通った帯が、ゆったりうねりながら重なる。重なった所は明るくなる
vec3 draw(vec2 p)
{
    vec3 color = tint(0.3) * 0.035 * (1.0 + pulse.x) * exp(-p.y * p.y * 1.2);
    for (int i = 0; i < 6; ++i) {
        float n = float(i) / 5.0;
        float v = level(0.05 + n * 0.75);
        float t = flow * (0.22 + 0.10 * n) + float(i) * 2.4;
        float x = p.x * (0.85 + 0.25 * n);
        float centre = (0.5 - n) * 0.55 + 0.30 * sin(x * 1.05 + t) + 0.13 * sin(x * 1.9 - t * 0.8 + n * 5.0);
        float wide = 0.13 + (0.22 + 0.16 * v) * (0.5 + 0.5 * sin(x * 0.8 - t * 0.6 + n * 9.0)); // 帯のねじれ
        float s = (p.y - centre) / wide;                     // 帯の下の端が -1、上の端が 1
        float sheet = pow(clamp(s * 0.5 + 0.5, 0.0, 1.0), 1.7) * smoothstep(1.0, 0.72, s); // 下へ向かって透ける
        float sheen = exp(-(s - 0.62) * (s - 0.62) * 14.0);  // 上の縁の、やわらかい照り
        float dense = 0.55 + 0.09 / wide;                    // 細くねじれた所ほど濃い
        float along = 0.75 + 0.25 * sin(x * 1.3 + t * 0.7 + n * 3.0);
        vec3 silk = tint(-0.2 + n * 0.95 + 0.22 * sin(x * 0.6 + t * 0.3));
        color += silk * (sheet * 0.26 + sheen * (0.10 + 0.16 * v)) * dense * along * (0.65 + 0.7 * v);
    }
    return color;
}
