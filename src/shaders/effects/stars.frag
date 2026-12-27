#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 星の中を進む。速さは曲の BPM で決まり、速いほど尾を引く
vec3 draw(vec2 p)
{
    p = turn(ride * 0.03) * p;
    float r = length(p);
    float dot1 = 2.0 / size.y; // 1 ドット
    vec2 ray = p / max(r, 0.001);
    vec3 color = tint(0.4) * exp(-r * 3.2) * (0.05 + 0.22 * pulse.w);
    for (int i = 0; i < 14; ++i) {
        float n = float(i) / 14.0;
        float z = fract(n - ride * 0.16);             // 1 = 奥、0 = 目の前
        float turnd = mod(floor(n - ride * 0.16), 512.0);
        float scale = z * 8.0;
        vec2 at = p * scale + 30.0 * hash2(vec2(float(i), turnd));
        vec2 cell = floor(at);
        vec2 q = fract(at) - 0.5 - (hash2(cell + 3.7) - 0.5) * 0.6;
        vec2 rim = 0.5 - abs(fract(at) - 0.5);
        float inside = smoothstep(0.0, 0.08, min(rim.x, rim.y)); // 升目の境で、光が切れて見えないように
        q /= max(scale, 0.05);                        // 画面の上の長さに戻す。近くても、ぼけた玉にしない
        float kind = hash(cell + float(i));
        float near = 1.0 - z;
        float tail = r * near * near * (0.012 + 0.055 * pace);
        float along = dot(q, ray);
        float behind = clamp(-along / max(tail, 0.0001), 0.0, 1.0);
        float far = length(q - ray * clamp(along, -tail, 0.0));
        float thick = dot1 * (0.7 + 1.7 * near * near) * (0.7 + 0.6 * hash(cell + 9.1));
        float star = smoothstep(thick + dot1, thick - dot1 * 0.3, far) * (1.0 - 0.85 * behind);
        float halo = exp(-length(q) / (thick * 2.6)) * 0.28; // 芯のまわりだけ、わずかに光る
        float bright = step(0.35, kind) * smoothstep(0.0, 0.3, near) * smoothstep(0.0, 0.08, z);
        color += mix(tint(kind * 2.0), vec3(1.0), 0.6) * bright * (0.45 + 1.5 * level(kind)) * (star * 1.5 + halo) * inside;
    }
    return color;
}
