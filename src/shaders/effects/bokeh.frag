#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 漂う玉ボケ
vec3 draw(vec2 p)
{
    vec3 color = mix(tint(0.1), tint(0.9), 0.5 + 0.5 * p.x) * (0.045 + 0.06 * pulse.x) * (1.0 - 0.3 * p.y);
    for (int k = 0; k < 4; ++k) {
        float layer = float(k);
        float grid = 1.15 + layer * 0.55;
        vec2 at = p * grid + vec2(flow * (0.05 + 0.02 * layer) + layer * 7.7, -flow * (0.10 + 0.03 * layer));
        vec2 base = floor(at);
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                vec2 cell = base + vec2(float(i), float(j));
                vec2 h = hash2(cell + layer * 19.0);
                vec2 centre = cell + 0.5 + 0.38 * sin(flow * 0.25 + 6.28 * h);
                float v = level(h.x);
                float radius = 0.16 + 0.30 * h.y + 0.14 * v;
                float d = length(at - centre);
                float soft = 0.012 + 0.09 * fract(layer * 0.37 + h.x);
                float disc = smoothstep(radius, radius - soft, d);
                float rim = disc * smoothstep(radius - 0.10 - soft, radius - soft, d);
                color += tint(h.y * 1.8 + layer * 0.3) * (disc * 0.40 + rim * 0.45) * (0.10 + 0.85 * v * v) * step(0.32, h.x + h.y);
            }
        }
    }
    return color;
}
