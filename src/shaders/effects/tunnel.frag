#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 光る筒の中を進む
vec3 draw(vec2 p)
{
    p += 0.18 * vec2(sin(flow * 0.31), cos(flow * 0.23));
    float r = max(length(p), 0.02);
    float a = atan(p.y, p.x) / (2.0 * PI);
    float deep = 0.55 / r + flow * 0.55;
    a += 0.10 * sin(deep * 0.7) + flow * 0.015;
    float ring = floor(deep * 3.0);
    float slot = floor(a * 20.0);
    float v = level(hash(vec2(mod(slot, 20.0), ring)));
    vec2 f = abs(vec2(fract(a * 20.0), fract(deep * 3.0)) - 0.5);
    float soft = 0.04 + 0.03 / (r + 0.2);
    float tile = smoothstep(0.46, 0.46 - soft, f.x) * smoothstep(0.46, 0.46 - soft, f.y);
    float lines = max(smoothstep(0.44, 0.5, f.x), smoothstep(0.44, 0.5, f.y));
    // 奥は模様が細かくなりすぎるので、霞ませて、出口の 1 つの光に溶かす
    float fog = smoothstep(0.14, 0.80, r);
    vec3 far = tint((0.55 / 0.28 + flow * 0.55) * 0.27 + 0.4); // 奥のタイルと同じ色で、一緒に移っていく
    vec3 color = mix(far, tint(ring * 0.09 + v), smoothstep(0.12, 0.50, r)) * (tile * v * v * 1.7 + lines * (0.10 + 0.30 * pulse.y)) * fog;
    float mouth = exp(-r * 9.0);
    color += (far * (0.75 * exp(-r * 3.6) + 0.5 * mouth) + vec3(0.8) * mouth * mouth) * (0.8 + 0.35 * pulse.w);
    return color;
}
