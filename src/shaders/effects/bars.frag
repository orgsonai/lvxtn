#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 高さ別の柱と、床への映り込み
vec3 draw(vec2 p)
{
    float wide = size.x / size.y;
    float x = abs(p.x) / wide;
    float count = floor(24.0 * max(1.0, wide * 0.7));
    float cell = floor(x * count);
    float v = level((cell + 0.5) / count);
    float edge = abs(fract(x * count) - 0.5);
    float body = smoothstep(0.36, 0.30, edge);
    float floorY = -0.42;
    float y = p.y - floorY;
    float tall = 0.03 + v * 1.25;
    vec3 color = tint(cell / count * 1.4);
    float up = body * smoothstep(0.012, -0.012, y - tall) * step(0.0, y);
    float down = body * smoothstep(0.03, -0.03, -y - tall * 0.6) * step(y, 0.0) * exp(y * 5.0) * 0.35;
    float cap = body * smoothstep(0.016, 0.0, abs(y - tall)) * 0.9;
    float haze = exp(-abs(y) * 3.0) * (0.05 + 0.22 * v + 0.12 * pulse.w);
    return color * (up * (0.35 + 0.9 * clamp(y / 1.2, 0.0, 1.0)) + down + haze) + vec3(cap) * 0.7;
}
