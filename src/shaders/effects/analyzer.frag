#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 目盛りの付いた、昔ながらの表示。頂点が少し残る
vec3 draw(vec2 p)
{
    float wide = size.x / size.y;
    vec2 room = vec2(wide * 0.86, 0.74);
    vec2 at = (p / room) * 0.5 + 0.5;
    vec3 color = vec3(0.008, 0.012, 0.014);
    if (at.x < 0.0 || at.x > 1.0 || at.y < 0.0 || at.y > 1.0)
        return color;
    float bands = 32.0;
    float steps = 30.0;
    float band = floor(at.x * bands);
    float mark = floor(at.y * steps);
    float x = (band + 0.5) / bands;
    float v = level(x);
    float hold = spread(crest, x);
    vec2 f = abs(vec2(fract(at.x * bands), fract(at.y * steps)) - 0.5);
    float cell = smoothstep(0.44, 0.40, f.x) * smoothstep(0.38, 0.30, f.y);
    float high = mark / (steps - 1.0);
    vec3 lamp = mix(vec3(0.10, 0.95, 0.35), vec3(1.0, 0.85, 0.10), smoothstep(0.50, 0.62, high));
    lamp = mix(lamp, vec3(1.0, 0.16, 0.10), smoothstep(0.78, 0.86, high));
    float lit = step(mark + 0.5, v * steps);
    float top1 = step(abs(mark - floor(hold * (steps - 1.0) + 0.5)), 0.4) * step(0.02, hold);
    color += lamp * cell * (0.035 + 0.62 * lit + 0.75 * top1 * (1.0 - lit));
    color += lamp * lit * 0.05; // まわりへにじむ光
    return color;
}
