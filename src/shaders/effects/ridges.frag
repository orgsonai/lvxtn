#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// 音の形の山が、手前へ重なる
vec3 draw(vec2 p)
{
    vec3 color = tint(0.9) * exp(-pow(p.y - 0.55, 2.0) * 5.0) * (0.10 + 0.35 * pulse.w);
    float wide = size.x / size.y;
    float shift = fract(flow * 0.55);
    float row = floor(flow * 0.55);
    // 手前から順に見て、最初に当たった山の色にする
    for (int i = 0; i < 26; ++i) {
        float depth = (float(i) + 1.0 - shift) / 26.0;
        float id = float(i) + row;
        float far = 1.0 - depth;
        float x = p.x / wide * (1.0 + depth * 0.7);
        float hill = exp(-x * x * 4.5);
        float shape = noise(vec2(x * 9.0 + id * 7.3, id * 3.1)) * 0.65 + noise(vec2(x * 24.0 - id * 5.1, id)) * 0.35;
        float tall = hill * shape * (0.08 + 0.95 * level(abs(x) * 0.9 + 0.12 * hash(vec2(id, 2.0)))) + 0.02 * shape;
        float y = p.y - (-1.05 + depth * 1.35 + tall * (0.35 + 0.5 * far));
        if (y < 0.0) {
            float near = smoothstep(0.0, 0.12, depth) * smoothstep(1.0, 0.8, depth);
            return tint(depth * 1.3) * (smoothstep(-0.016 * (0.5 + far), 0.0, y) * (0.5 + 1.2 * tall) + 0.05 * smoothstep(-0.3, 0.0, y))
                 * mix(0.25, 1.0, near) * 1.4;
        }
    }
    return color;
}
