#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 星空に浮かぶ、淡いガスの雲
float starfield(vec2 p, float grid, float rare)
{
    vec2 cell = floor(p * grid);
    vec2 q = fract(p * grid) - 0.5 - (hash2(cell) - 0.5) * 0.7;
    float kind = hash(cell + 7.0);
    float shine = 0.6 + 0.4 * sin(flow * (1.0 + 3.0 * kind) + kind * 40.0);
    return step(rare, kind) * shine * 0.0035 / (dot(q, q) + 0.0025) * smoothstep(0.5, 0.2, length(q));
}

vec3 draw(vec2 p)
{
    vec2 q = turn(0.45 + flow * 0.008) * p;
    vec2 drift = vec2(flow * 0.018, -flow * 0.010);
    float band = exp(-q.y * q.y * 2.2);                     // 雲は、斜めの帯に集まる
    float soft = fbm(q * 0.9 + drift + 4.0);
    float fine = fbm(q * 2.1 - drift * 1.6 + soft * 0.8 + 11.0);
    float gas = smoothstep(0.30, 0.85, soft * 0.65 + fine * 0.45) * band;
    float dust = smoothstep(0.42, 0.68, fbm(q * vec2(1.7, 3.0) + drift + 23.0)) * band; // 光をさえぎる塵
    float core = exp(-dot(q - vec2(0.25, 0.0), q - vec2(0.25, 0.0)) * 3.2);
    vec3 color = vec3(0.006, 0.008, 0.018);
    color += tint(0.15 + soft * 0.5) * gas * (0.30 + 0.55 * pulse.y);
    color += tint(0.75) * gas * gas * fine * (0.35 + 0.8 * pulse.x);
    color += mix(tint(0.5), vec3(1.0, 0.93, 0.85), 0.6) * core * gas * (0.35 + 0.9 * pulse.w);
    color *= 1.0 - 0.72 * dust * (1.0 - 0.5 * core);
    float hidden = 1.0 - 0.6 * dust;
    color += vec3(0.85, 0.90, 1.0) * starfield(p + flow * 0.002, 26.0, 0.72) * hidden * (0.35 + 0.8 * pulse.z);
    color += vec3(1.0, 0.92, 0.82) * starfield(p + 5.0 + flow * 0.004, 9.0, 0.80) * hidden * (0.55 + 0.9 * pulse.z);
    return color;
}
