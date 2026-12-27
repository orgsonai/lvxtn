#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 次々に開く花火
vec3 draw(vec2 p)
{
    vec3 color = mix(vec3(0.012, 0.014, 0.030), tint(0.5) * 0.06, smoothstep(0.2, -1.1, p.y));
    for (int i = 0; i < 6; ++i) {
        float n = float(i);
        float time = flow * 0.30 + n / 6.0;
        float age = fract(time);
        vec2 h = hash2(vec2(n * 3.1, floor(time)));
        vec2 centre = vec2((h.x - 0.5) * 1.55 * size.x / size.y, 0.05 + 0.62 * h.y);
        vec3 paint = tint(h.x * 2.5 + n * 0.2);
        float v = level(0.05 + n / 7.0);
        // 上がって行く光
        float rise = clamp(age / 0.22, 0.0, 1.0);
        vec2 rocket = p - vec2(centre.x, mix(-1.15, centre.y, 1.0 - pow(1.0 - rise, 2.0)));
        color += paint * step(age, 0.22) * exp(-abs(rocket.x) * 160.0) * smoothstep(-0.24, 0.0, rocket.y) * step(rocket.y, 0.0) * 0.8;
        // 開いた後
        float open = clamp((age - 0.22) / 0.78, 0.0, 1.0);
        vec2 q = p - centre;
        q.y += open * open * 0.22;
        float radius = (0.42 + 0.30 * h.y) * (1.0 - pow(1.0 - open, 3.5));
        float d = length(q);
        float a = atan(q.y, q.x) / (2.0 * PI);
        float fade = step(0.22, age) * pow(1.0 - open, 1.5);
        for (int k = 0; k < 3; ++k) {
            float ring = 1.0 - float(k) * 0.30;
            float count = 30.0 - float(k) * 8.0;
            float slot = floor(a * count + h.x * 7.0 * float(k));
            float spread = (fract(a * count + h.x * 7.0 * float(k)) - 0.5) / count * 2.0 * PI * d;
            float reach = radius * ring * (0.88 + 0.22 * hash(vec2(slot, n + floor(time))));
            float along = d - reach;
            float tail = smoothstep(-0.16 * (1.2 - open), 0.0, along) * step(along, 0.0);
            float spark = 0.00010 / (spread * spread + along * along + 0.00008);
            float twinkle = 0.55 + 0.45 * sin(slot * 7.0 + flow * 9.0);
            color += mix(paint, tint(h.y * 2.0 + float(k)), 0.5) * fade
                   * (spark * 2.4 * twinkle + tail * exp(-abs(spread) * 170.0) * 1.5) * (0.55 + 1.4 * v);
        }
        color += paint * exp(-d * 5.0) * fade * exp(-open * 9.0) * 1.6;
    }
    return color;
}
