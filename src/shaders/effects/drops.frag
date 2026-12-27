#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 溶け合ってはなれる玉
vec3 draw(vec2 p)
{
    float sum = 0.0;
    vec2 slope = vec2(0.0);
    float hue = 0.0;
    for (int i = 0; i < 10; ++i) {
        float n = float(i);
        vec2 h = hash2(vec2(n, 4.0));
        vec2 centre = vec2(sin(flow * (0.21 + 0.17 * h.x) + n * 2.4) * (0.55 + 0.75 * h.y) * size.x / size.y * 0.62,
                           cos(flow * (0.26 + 0.15 * h.y) + n * 1.7) * 0.72);
        float v = level(n / 10.0);
        float radius = 0.13 + 0.07 * h.x + 0.17 * v;
        vec2 q = p - centre;
        float part = radius * radius / (dot(q, q) + 0.4 * radius * radius);
        sum += part;
        slope -= 2.0 * q * part / (dot(q, q) + 0.4 * radius * radius);
        hue += part * n * 0.17;
    }
    hue /= sum;
    float body = smoothstep(0.94, 1.06, sum);
    vec3 normal = normalize(vec3(-slope / sum * 0.16, 0.9));
    float light = max(dot(normal, normalize(vec3(-0.4, 0.7, 0.6))), 0.0);
    float shine = pow(light, 28.0);
    vec3 color = tint(hue) * body * (0.06 + 0.50 * light * light + 0.20 * pulse.w);
    color += body * vec3(1.0) * shine * 0.8;
    color += tint(hue + 0.4) * (1.0 - body) * pow(min(sum, 1.0), 3.0) * (0.22 + 0.35 * pulse.x);
    return color + tint(0.8) * 0.03;
}
