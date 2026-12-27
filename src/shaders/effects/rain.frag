#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 落ちて来る光の筋
vec3 draw(vec2 p)
{
    vec3 color = tint(0.5) * exp(-(p.y + 1.0) * 2.2) * (0.09 + 0.22 * pulse.x);
    for (int k = 0; k < 4; ++k) {
        float layer = float(k);
        float count = 13.0 + layer * 9.0;
        float x = p.x * count * 0.5 + layer * 3.3 + p.y * 0.25;
        float slot = floor(x);
        float h = hash(vec2(slot, layer));
        float v = level(h);
        float fall = p.y * (0.42 - 0.05 * layer) + flow * (0.30 + 0.34 * h) * (1.0 - 0.12 * layer) + h * 11.0;
        float drop = fract(fall);
        float which = hash(vec2(slot, floor(fall) + layer * 31.0));
        float off = (fract(x) - 0.5 - (which - 0.5) * 0.4) / count * 2.0;
        float tail = pow(1.0 - drop, 5.0) * smoothstep(0.0, 0.012, drop);
        float thin = 0.0028 + 0.0022 / (1.0 + layer);
        float line = exp(-off * off / (thin * thin));
        float tip = min(drop, 1.0 - drop);
        float head = exp(-(off * off * 9000.0 + tip * tip * 7000.0));
        color += tint(h * 1.8 + layer * 0.2) * (line * tail + head * 0.8) * (0.16 + 1.5 * v) * step(0.25, which);
    }
    return color;
}
