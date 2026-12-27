#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 奥から流れて来る星
vec3 draw(vec2 p)
{
    p = turn(flow * 0.05) * p;
    float r = length(p);
    vec3 color = tint(0.4) * exp(-r * 2.4) * (0.10 + 0.55 * pulse.w);
    vec2 ray = p / max(r, 0.001);
    for (int i = 0; i < 9; ++i) {
        float n = float(i) / 9.0;
        float z = fract(n - flow * 0.16);
        float round1 = floor(n - flow * 0.16);
        vec2 at = p * z * 7.0 + 30.0 * hash2(vec2(float(i), round1));
        vec2 cell = floor(at);
        vec2 q = fract(at) - 0.5 - (hash2(cell + 3.7) - 0.5) * 0.6;
        vec2 rim = 0.5 - abs(fract(at) - 0.5);
        float inside = smoothstep(0.0, 0.18, min(rim.x, rim.y)); // 升目の境で、光が切れて見えないように
        // 流れる向きに、少し伸ばす
        float along = dot(q, ray);
        float across = length(q - ray * along);
        float far = length(vec2(across, along * mix(1.0, 0.35, r / (r + 0.6))));
        float kind = hash(cell + float(i));
        float bright = step(0.45, kind) * smoothstep(0.0, 0.25, 1.0 - z) * smoothstep(0.0, 0.10, z);
        float v = level(kind);
        color += mix(tint(kind * 2.0), vec3(1.0), 0.45) * bright * (0.35 + 1.4 * v) * pow(0.055 / (far + 0.02), 2.0) * 0.55 * inside * smoothstep(0.42, 0.10, far);
    }
    return color;
}
