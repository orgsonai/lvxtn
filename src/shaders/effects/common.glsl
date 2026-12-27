// 全部のエフェクトの共通部分。値の意味は src/app/Rhythm.h。
// 1 つのエフェクトは vec3 draw(vec2 p) を書くだけ。p は画面の真ん中が 0、上下の端が ±1

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float flow;   // 音に合わせて進む時の流れ
    float tone;   // 今の色あい。ゆっくり回る
    float reveal; // 0 = まだ見えない、1 = 全部出た。間は、まだらに染み出す
    float seed;
    vec4 low;     // 音の強さ。低い方から 4 つずつ
    vec4 mid;
    vec4 high;
    vec4 treble;
    vec4 pulse;   // 低い音・真ん中・高い音・拍
    vec2 size;
    mat4 crest;   // 16 段の、最近の頂点
    mat4 wave0;   // 今の波の形。64 点を 16 点ずつ
    mat4 wave1;
    mat4 wave2;
    mat4 wave3;
    mat4 haze;    // 波の大きさの名残。横に 16 段
    mat4 shots;   // 花火の 8 発
    float ride;   // 曲の速さ（BPM）で進む時の流れ
    float pace;   // その速さ。ふつうの曲で 1 くらい
};

const float PI = 3.14159265;

// x = 0（低い音）〜1（高い音）の強さ
float level(float x)
{
    float at = clamp(x, 0.0, 1.0) * 15.0;
    vec4 near = vec4(0.0, 1.0, 2.0, 3.0);
    vec4 none = vec4(0.0);
    return dot(low, max(none, 1.0 - abs(at - near))) + dot(mid, max(none, 1.0 - abs(at - near - 4.0)))
         + dot(high, max(none, 1.0 - abs(at - near - 8.0))) + dot(treble, max(none, 1.0 - abs(at - near - 12.0)));
}

// 行列に 4 つずつ詰めた 16 個から、x = 0〜1 の所の値
float spread(mat4 m, float x)
{
    float at = clamp(x, 0.0, 1.0) * 15.0;
    vec4 near = vec4(0.0, 1.0, 2.0, 3.0);
    vec4 none = vec4(0.0);
    return dot(m[0], max(none, 1.0 - abs(at - near))) + dot(m[1], max(none, 1.0 - abs(at - near - 4.0)))
         + dot(m[2], max(none, 1.0 - abs(at - near - 8.0))) + dot(m[3], max(none, 1.0 - abs(at - near - 12.0)));
}

float hash(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

vec2 hash2(vec2 p)
{
    return vec2(hash(p), hash(p + 57.3));
}

float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbm(vec2 p)
{
    float sum = 0.0;
    float part = 0.5;
    for (int i = 0; i < 5; ++i) {
        sum += part * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 3.1;
        part *= 0.5;
    }
    return sum;
}

mat2 turn(float a)
{
    return mat2(cos(a), sin(a), -sin(a), cos(a));
}

// 今の色あいのまわりの色。t を 1 動かすと、色あいが 3 分の 1 だけ回る
vec3 tint(float t)
{
    vec3 pure = 0.5 + 0.5 * cos(2.0 * PI * (tone + t * 0.33 + vec3(0.0, 0.67, 0.33)));
    return mix(vec3(dot(pure, vec3(0.3, 0.6, 0.1))), pure, 0.82);
}

float glow(float distance, float width)
{
    return width / (abs(distance) + width * 0.6);
}

vec3 draw(vec2 p);

void main()
{
    vec2 p = (qt_TexCoord0 - 0.5) * 2.0 * vec2(size.x / size.y, -1.0);
    vec3 color = max(draw(p), 0.0);
    color = 1.0 - exp(-color * 2.0);                       // 明るい所が白くつぶれないように
    color *= 1.0 - 0.28 * smoothstep(0.5, 2.2, length(p)); // 端を少し落とす
    color += (hash(gl_FragCoord.xy) - 0.5) / 255.0;         // 暗い所の色の段を消す
    float order = fbm(p * 1.4 + seed);
    float shown = smoothstep(0.0, 1.0, (reveal * 1.8 - order) / 0.8);
    fragColor = vec4(clamp(color, 0.0, 1.0) * shown, shown) * qt_Opacity;
}
