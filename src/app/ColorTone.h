#pragma once

#include <QVector4D>

#include <algorithm>

// 色の調整の、行列では書けない所。画面のシェーダー（src/shaders/tone.glsl）と同じ計算にしておく
namespace ColorTone {

inline void spread(float &r, float &g, float &b, const QVector4D &tones)
{
    const float v = std::max({r, g, b});
    const float dark = 1 - v;
    float gain = 1 + tones.x() * (tones.x() > 0 ? 2.f : 0.8f) * dark * dark * dark * dark;
    gain *= 1 + tones.y() * (tones.y() > 0 ? 1.f : 1.5f) * v * v * dark;
    r *= gain;
    g *= gain;
    b *= gain;
}

inline void enrich(float &r, float &g, float &b, const QVector4D &tones)
{
    const float width = std::max({r, g, b}) - std::min({r, g, b});
    const float skin = std::clamp(2 * std::min(r - g, g - b) / std::max(width, 0.0001f), 0.f, 1.f);
    const float light = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const float more = 1 + tones.z() * (1 - width) * (1 - 0.5f * skin);
    r = std::clamp(light + (r - light) * more, 0.f, 1.f);
    g = std::clamp(light + (g - light) * more, 0.f, 1.f);
    b = std::clamp(light + (b - light) * more, 0.f, 1.f);
}

} // namespace ColorTone
