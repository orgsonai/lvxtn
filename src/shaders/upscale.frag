#version 440

// 小さい絵を大きく出す時に、輪郭をなめらかに整える。
// 輪郭の向きを調べ、輪郭に沿っては長く、横切る向きには鋭く混ぜる
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 pixels; // 元の絵の大きさ
    vec2 flip;   // 反転する向きは 1
};
layout(binding = 1) uniform sampler2D source;

const float PI = 3.14159265;

float weight(float r)
{
    if (r < 0.0001)
        return 1.0;
    if (r >= 2.0)
        return 0.0;
    float x = PI * r;
    return 2.0 * sin(x) * sin(x / 2.0) / (x * x);
}

void main()
{
    vec2 place = mix(qt_TexCoord0, 1.0 - qt_TexCoord0, flip) * pixels - 0.5;
    vec2 base = floor(place);
    vec2 f = place - base;

    vec4 c[16];
    float l[16];
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 at = clamp(base + vec2(x - 1, y - 1), vec2(0.0), pixels - 1.0);
            c[y * 4 + x] = textureLod(source, (at + 0.5) / pixels, 0.0);
            l[y * 4 + x] = dot(c[y * 4 + x].rgb, vec3(0.299, 0.587, 0.114));
        }
    }

    // 近くの 4 点での明るさの傾きから、輪郭の向きとはっきりさ
    vec3 tensor = vec3(0.0);
    for (int y = 1; y < 3; ++y) {
        for (int x = 1; x < 3; ++x) {
            int i = y * 4 + x;
            vec2 slope = vec2(l[i + 1] - l[i - 1], l[i + 4] - l[i - 4]);
            float w = (x == 1 ? 1.0 - f.x : f.x) * (y == 1 ? 1.0 - f.y : f.y);
            tensor += w * vec3(slope.x * slope.x, slope.y * slope.y, slope.x * slope.y);
        }
    }
    float angle = 0.5 * atan(2.0 * tensor.z, tensor.x - tensor.y + 1e-7);
    vec2 across = vec2(cos(angle), sin(angle));
    vec2 along = vec2(-across.y, across.x);
    float total = tensor.x + tensor.y;
    float clear = length(vec2(tensor.x - tensor.y, 2.0 * tensor.z)) / (total + 1e-5);
    clear *= smoothstep(0.0005, 0.01, total); // 平らな所のざらつきを、輪郭と間違えない

    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 d = vec2(x - 1, y - 1) - f;
            float r = length(vec2(dot(d, across) * (1.0 + 0.15 * clear), dot(d, along) * (1.0 - 0.45 * clear)));
            float w = weight(r);
            sum += c[y * 4 + x] * w;
            weights += w;
        }
    }
    vec4 low = min(min(c[5], c[6]), min(c[9], c[10]));
    vec4 high = max(max(c[5], c[6]), max(c[9], c[10]));
    fragColor = clamp(sum / weights, low, high) * qt_Opacity; // 輪郭の外に、にじんだ線が出ないように
}
