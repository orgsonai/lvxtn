// 色の調整の、行列では書けない所。src/app/ColorTone.h と同じ計算にしておく
// tones: x = 影、y = 明るい所、z = 自然な鮮やかさ。どれも -1〜1 で、0 が元のまま

// 一番明るい成分で決めた倍率を、3 色に同じだけ掛ける。色合いは変わらず、1 も越えない
vec3 spread(vec3 color, vec4 tones)
{
    float v = max(color.r, max(color.g, color.b));
    float dark = 1.0 - v;
    float gain = 1.0 + tones.x * (tones.x > 0.0 ? 2.0 : 0.8) * dark * dark * dark * dark;
    gain *= 1.0 + tones.y * (tones.y > 0.0 ? 1.0 : 1.5) * v * v * dark;
    return color * gain;
}

// 色の薄い所ほど濃くする。肌のような橙は半分にする
vec3 enrich(vec3 color, vec4 tones)
{
    float width = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
    float skin = clamp(2.0 * min(color.r - color.g, color.g - color.b) / max(width, 0.0001), 0.0, 1.0);
    float light = dot(color, vec3(0.2126, 0.7152, 0.0722));
    return clamp(light + (color - light) * (1.0 + tones.z * (1.0 - width) * (1.0 - 0.5 * skin)), 0.0, 1.0);
}
