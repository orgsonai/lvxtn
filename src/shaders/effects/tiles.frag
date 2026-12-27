#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 音に合わせて灯る升目
vec3 draw(vec2 p)
{
    p = turn(0.18 * sin(flow * 0.06)) * p * (3.6 + 0.4 * sin(flow * 0.09)) + vec2(flow * 0.12, flow * 0.07);
    // 六角形に敷き詰める
    vec2 s = vec2(1.0, 1.7320508);
    vec4 centre = floor(vec4(p, p - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
    vec4 h = vec4(p - centre.xy * s, p - (centre.zw + 0.5) * s);
    vec4 found = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? vec4(h.xy, centre.xy) : vec4(h.zw, centre.zw + 9.5);
    vec2 q = abs(found.xy);
    float d = 0.5 - max(q.x, dot(q, s * 0.5));
    float kind = hash(found.zw);
    float wander = noise(found.zw * 0.35 + flow * 0.22);
    float v = level(kind) * smoothstep(0.25, 0.75, wander + 0.25 * pulse.w);
    float face = smoothstep(0.02, 0.07, d);
    vec3 color = tint(kind * 0.7 + wander * 1.4) * face * (0.035 + 1.45 * v * v) * (0.55 + 0.9 * d);
    color += tint(kind * 0.7 + wander * 1.4 + 0.3) * smoothstep(0.035, 0.0, abs(d - 0.045)) * (0.07 + 0.85 * v);
    return color;
}
