#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 渦を巻く雲
vec3 draw(vec2 p)
{
    vec2 q = p * 0.95;
    float t = flow * 0.10;
    vec2 a = vec2(fbm(q + t), fbm(q + vec2(5.2, 1.3) - t * 0.8));
    vec2 b = vec2(fbm(q + 2.6 * a + vec2(1.7, 9.2) + t * 0.7), fbm(q + 2.6 * a + vec2(8.3, 2.8) - t * 0.6));
    float cloud = fbm(q + 2.4 * b + 0.25 * pulse.x);
    float dense = smoothstep(0.28, 0.85, cloud);
    vec3 color = tint(a.x * 1.7) * dense * (0.26 + 0.7 * pulse.x);
    color += tint(b.y * 2.0 + 0.8) * pow(smoothstep(0.35, 0.85, b.x), 2.0) * (0.22 + 0.8 * pulse.y);
    color += vec3(1.0, 0.95, 0.9) * pow(dense, 5.0) * (0.25 + 1.3 * pulse.w);
    float star = hash(floor(p * 90.0));
    color += step(0.9965, star) * smoothstep(0.5, 0.0, length(fract(p * 90.0) - 0.5)) * (0.3 + 0.9 * pulse.z) * (1.0 - dense);
    return color;
}
