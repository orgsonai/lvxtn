#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 雨粒が落ちて広がる波紋。水面の傾きを求め、空の色と光の映り方を変える
vec2 onWater(vec2 p)
{
    float k = 3.0 / (2.6 - p.y); // 奥ほど寝かせて見る
    return vec2(p.x * k, k * 7.2);
}

vec3 draw(vec2 p)
{
    vec2 at = onWater(p);
    vec2 lean = 0.05 * vec2(cos(at.x * 1.7 + at.y * 0.7 + flow * 0.5), sin(at.y * 1.6 - at.x * 0.6 - flow * 0.4)); // 静かな揺れ
    vec3 own = vec3(0.0);
    for (int i = 0; i < 12; ++i) {
        float n = float(i);
        float time = flow * 0.20 + n * 0.618;
        float age = fract(time);
        vec2 h = hash2(vec2(n * 1.7 + 0.3, mod(floor(time), 512.0)));
        vec2 centre = onWater(vec2((h.x - 0.5) * 1.9 * size.x / size.y, h.y * 1.8 - 1.0));
        vec2 to = at - centre;
        float d = length(to);
        float r = age * 2.1;
        float v = level(n / 12.0);
        float train = exp(-(d - r) * (d - r) * (d < r ? 6.0 : 90.0)); // 先頭ははっきり、内側へ何本か続く
        float power = train * pow(1.0 - age, 1.3) * smoothstep(0.0, 0.04, age) * (0.35 + 0.95 * v);
        float steep = cos((d - r) * 34.0) * power;
        lean += to / max(d, 0.05) * steep * 0.55;
        own += tint(h.x * 0.9 + 0.1) * pow(max(steep, 0.0), 2.5) * 1.05;
        own += mix(tint(h.x * 0.9 + 0.1), vec3(1.0), 0.6) * exp(-d * d * 420.0) * exp(-age * 26.0) * (0.4 + v); // 落ちた瞬間のしぶき
    }
    float far = p.y * 0.5 + 0.5;
    vec3 deep = mix(vec3(0.004, 0.010, 0.020), tint(0.45) * 0.045, far);
    // 傾きで、映る空の高さが変わる
    float sky = clamp(0.30 + 0.35 * far + lean.y * 0.9 + lean.x * 0.25, 0.0, 1.0);
    vec3 color = deep + mix(tint(0.55), tint(0.15), sky) * sky * sky * sky * (0.50 + 0.18 * pulse.x);
    // 奥の明かりが、水面で縦に伸びて揺れる
    float path = (p.x + lean.x * 0.9) / (0.20 + 0.22 * far);
    color += mix(tint(0.2), vec3(1.0, 0.95, 0.85), 0.6) * exp(-path * path) * smoothstep(-1.1, 1.0, p.y) * (0.10 + 0.75 * max(lean.y, 0.0));
    return color + own;
}
