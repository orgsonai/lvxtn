#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 拍ごとに広がる波紋
float surface(vec2 p)
{
    float sum = 0.10 * fbm(p * 2.2 + flow * 0.12);
    for (int i = 0; i < 7; ++i) {
        float n = float(i);
        float time = flow * 0.34 + n / 7.0;
        float age = fract(time);
        vec2 centre = (hash2(vec2(n, floor(time))) - 0.5) * vec2(size.x / size.y * 1.9, 1.7);
        float d = length(p - centre) - age * 1.7;
        float v = level(n / 8.0);
        sum += sin(d * 34.0) * exp(-d * d * 34.0) * (1.0 - age) * smoothstep(0.0, 0.08, age) * (0.020 + 0.075 * v);
    }
    return sum;
}

vec3 draw(vec2 p)
{
    float e = 0.006;
    float h = surface(p);
    vec2 slope = vec2(surface(p + vec2(e, 0.0)) - h, surface(p + vec2(0.0, e)) - h) / e;
    vec3 normal = normalize(vec3(-slope, 0.9));
    vec3 light = normalize(vec3(0.35, 0.65, 0.75));
    float shine = pow(max(dot(reflect(-light, normal), vec3(0.0, 0.0, 1.0)), 0.0), 26.0);
    float face = max(dot(normal, light), 0.0);
    vec3 color = mix(tint(0.0), tint(0.9), 0.5 + 0.5 * p.y + 0.35 * slope.x) * (0.10 + 0.34 * face * face + 0.25 * pulse.x);
    return color + mix(tint(0.4), vec3(1.0), 0.7) * shine * (0.55 + 0.9 * pulse.w);
}
