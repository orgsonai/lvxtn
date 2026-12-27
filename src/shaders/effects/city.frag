#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 音で窓が灯る夜景
vec3 draw(vec2 p)
{
    float wide = size.x / size.y;
    float ground = -0.46;
    float mirror = step(p.y, ground);
    vec2 q = p;
    if (p.y < ground) { // 水に映る街。少し揺らす
        q.y = ground + (ground - p.y) * 1.25;
        q.x += (noise(vec2(p.x * 5.0, p.y * 34.0 - flow * 1.6)) - 0.5) * 0.07 * (ground - p.y + 0.12) * 3.0;
    }
    vec3 color = mix(tint(0.55) * (0.10 + 0.14 * pulse.x), vec3(0.008, 0.010, 0.026), smoothstep(-0.45, 0.75, q.y));
    vec2 star = floor(q * 48.0);
    color += step(0.988, hash(star)) * smoothstep(0.4, 0.0, length(fract(q * 48.0) - 0.5)) * smoothstep(0.1, 0.6, q.y) * (0.25 + 0.6 * pulse.z);
    // 奥から手前へ 3 列
    for (int k = 0; k < 3; ++k) {
        float row = float(k);
        float scale = 7.5 - row * 1.6;
        float x = q.x * scale + row * 13.7 + flow * 0.035 * (1.0 + row);
        float lot = floor(x);
        float h = hash(vec2(lot, row + 3.0));
        float inside = abs(fract(x) - 0.5);
        float half1 = 0.36 + 0.12 * hash(vec2(lot, row + 9.0));
        float v = level(h);
        float tall = ground + (0.22 + 0.62 * h * h + 0.16 * hash(vec2(lot, 5.0))) * (1.15 - row * 0.22);
        float wall = step(inside, half1) * step(q.y, tall);
        color = mix(color, tint(0.5) * (0.020 + 0.010 * row) + vec3(0.004, 0.005, 0.012), wall);
        // 窓。下から音の高さまで灯る
        vec2 grid = vec2((fract(x) - 0.5) * 11.0, (q.y - ground) * (24.0 - row * 3.0));
        vec2 pane = floor(grid);
        vec2 f = abs(fract(grid) - 0.5);
        float window = smoothstep(0.36, 0.26, f.x) * smoothstep(0.34, 0.24, f.y) * step(inside, half1 - 0.05) * step(q.y, tall - 0.03) * step(0.5, pane.y);
        float share = (q.y - ground) / max(tall - ground, 0.01);
        float kind = hash(pane + vec2(lot * 17.0, row * 31.0));
        float lit = smoothstep(0.10, -0.10, share - v * 1.15) * step(0.22, kind) + step(0.86, kind) * 0.45;
        vec3 lamp = mix(vec3(1.0, 0.78, 0.46), tint(kind * 0.9 + h), 0.55);
        color += lamp * window * lit * (0.30 + 0.75 * v) * wall;
        // 屋上の赤い灯
        color += vec3(1.0, 0.16, 0.10) * step(0.72, h) * exp(-length(vec2((fract(x) - 0.5) / scale, q.y - tall)) * 90.0) * (0.25 + 1.2 * pulse.w);
    }
    color *= 1.0 - mirror * (0.45 + 0.35 * smoothstep(ground, -1.1, p.y));
    return color + tint(0.4) * exp(-abs(p.y - ground) * 60.0) * 0.10;
}
