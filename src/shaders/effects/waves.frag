#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 透き通った布の帯が、ねじれながら重なる。縁はくっきり、中は折り目に沿ってなめらかに明るくなる
vec3 draw(vec2 p)
{
    float dot1 = 2.0 / size.y; // 1 ドット
    vec3 color = mix(tint(0.75), tint(0.2), p.y * 0.5 + 0.5) * (0.030 + 0.025 * pulse.x);
    for (int i = 0; i < 5; ++i) {
        float n = float(i) / 4.0;
        float v = level(0.05 + n * 0.75);
        float t = flow * (0.20 + 0.09 * n) + float(i) * 2.4;
        float x = p.x * (0.85 + 0.25 * n);
        float middle = (0.5 - n) * 0.75 + 0.28 * sin(x * 1.05 + t) + 0.12 * sin(x * 1.9 - t * 0.8 + n * 5.0);
        float twist = (0.20 + 0.16 * v) * sin(x * 0.95 - t * 0.6 + n * 9.0) + 0.07 * sin(x * 2.1 + t * 0.5); // 0 をまたぐ所で裏返る
        float half1 = abs(twist) + 0.012;
        float across = (p.y - middle) / half1;                // 帯の下の縁が -1、上の縁が 1
        float inside = smoothstep(0.0, dot1 * 2.0, half1 - abs(p.y - middle));
        float side = twist > 0.0 ? across : -across;          // 裏返っても、同じ縁を追う
        float fold = 0.5 + 0.5 * sin(side * 3.4 + x * 1.7 - t * 0.9);
        fold = mix(fold, 0.5 + 0.5 * sin(side * 7.5 - x * 2.3 + t * 0.6), 0.35);
        float dense = min(0.55 + 0.045 / half1, 2.0);         // 細くねじれた所ほど、重なって濃い
        float lit = 0.07 + 0.36 * fold * fold + 0.30 * pow(clamp(side * 0.5 + 0.5, 0.0, 1.0), 4.0);
        vec3 cloth = tint(-0.2 + n * 0.95 + 0.22 * sin(x * 0.6 + t * 0.3) + 0.12 * side);
        color = color * (1.0 - 0.35 * inside) + cloth * lit * dense * inside * (0.55 + 0.75 * v);
    }
    return color;
}
