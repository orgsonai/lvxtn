#include "ColorState.h"

#include "CubeLut.h"

#include <QFileInfo>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {
// 人の目が感じる明るさの割合（BT.709）
constexpr float red = 0.2126f;
constexpr float green = 0.7152f;
constexpr float blue = 0.0722f;
constexpr const char *sliders[] = {"brightness", "contrast", "gamma", "saturation", "hue", "temperature",
                                   "shadows", "highlights", "blacks", "vibrance", "cast"};
} // namespace

bool ColorState::plain() const
{
    return m_brightness == 0 && m_contrast == 0 && m_gamma == 0 && m_saturation == 0 && m_hue == 0
        && m_temperature == 0 && m_shadows == 0 && m_highlights == 0 && m_blacks == 0 && m_vibrance == 0 && m_cast == 0
        && m_lut.isEmpty();
}

void ColorState::reset()
{
    if (plain())
        return;
    m_brightness = m_contrast = m_gamma = m_saturation = m_hue = m_temperature = 0;
    m_shadows = m_highlights = m_blacks = m_vibrance = m_cast = 0;
    m_lut.clear();
    m_lutSize = 0;
    emit changed();
}

QString ColorState::lutName() const
{
    return QFileInfo(m_lut).completeBaseName();
}

QVariantMap ColorState::values() const
{
    QVariantMap values;
    for (const char *key : sliders) {
        const double value = property(key).toDouble();
        if (value != 0)
            values.insert(QString::fromLatin1(key), value);
    }
    if (!m_lut.isEmpty())
        values.insert(QStringLiteral("lut"), m_lut);
    return values;
}

void ColorState::setValues(const QVariantMap &values)
{
    reset();
    for (const char *key : sliders)
        setProperty(key, std::clamp(values.value(QString::fromLatin1(key)).toDouble(), -100.0, 100.0));
    const QString lut = values.value(QStringLiteral("lut")).toString();
    if (!lut.isEmpty())
        useLut(QUrl::fromLocalFile(lut));
}

QString ColorState::useLut(const QUrl &file)
{
    const QString path = file.toLocalFile();
    int size = 0;
    if (!path.isEmpty()) {
        const CubeLut lut = CubeLut::load(path);
        if (!lut.valid())
            return tr("この LUT は使えません: %1（%2）").arg(QFileInfo(path).fileName(), lut.error());
        size = lut.stripSize();
    }
    m_lut = path;
    m_lutSize = size;
    emit changed();
    return {};
}

double ColorState::power() const
{
    return std::pow(2.0, -m_gamma / 100); // +100 で 0.5 乗。暗い所ほど明るくなる
}

QVector4D ColorState::tones() const
{
    return QVector4D(float(m_shadows), float(m_highlights), float(m_vibrance), 0) / 100;
}

QMatrix4x4 ColorState::matrix() const
{
    // 黒の締まり: 白は動かさず、黒の位置だけを変える
    const float floor = float(m_blacks) / 100 * 0.2f;
    const float stretch = 1 / (1 - floor);
    const float sink = -floor * stretch;
    const QMatrix4x4 blacks(stretch, 0, 0, sink, 0, stretch, 0, sink, 0, 0, stretch, sink, 0, 0, 0, 1);

    // 色かぶり: 緑と、赤・青を逆向きに動かす。白の明るさは変えない
    const float purple = 1 + float(m_cast) / 100 * 0.15f;
    const float leaf = 1 - float(m_cast) / 100 * 0.15f;
    const float even = 1 / (red * purple + green * leaf + blue * purple);
    const QMatrix4x4 cast(purple * even, 0, 0, 0, 0, leaf * even, 0, 0, 0, 0, purple * even, 0, 0, 0, 0, 1);

    // 色温度: 赤と青を逆向きに動かす。白の明るさは変えない
    const float warm = float(m_temperature) / 100 * 0.3f;
    const float r = 1 + warm;
    const float b = 1 - warm;
    const float keep = 1 / (red * r + green + blue * b);
    const QMatrix4x4 temperature(r * keep, 0, 0, 0, 0, keep, 0, 0, 0, 0, b * keep, 0, 0, 0, 0, 1);

    // コントラスト: 真ん中の灰色を中心に広げる。明るさ: 足す
    const float c = float(std::pow(2.0, m_contrast / 100));
    const float add = 0.5f - 0.5f * c + float(m_brightness) / 100 * 0.5f;
    const QMatrix4x4 tone(c, 0, 0, add, 0, c, 0, add, 0, 0, c, add, 0, 0, 0, 1);

    // 鮮やかさ: 0 で白黒、2 で 2 倍。灰色は動かない
    const float s = float(1 + m_saturation / 100);
    const float n = 1 - s;
    const QMatrix4x4 saturation(red * n + s, green * n, blue * n, 0, red * n, green * n + s, blue * n, 0,
                                red * n, green * n, blue * n + s, 0, 0, 0, 0, 1);

    // 色相: 明るさを保って色だけ回す（SVG の hueRotate と同じ考え方）。±100 で ±180 度
    const double angle = qDegreesToRadians(m_hue * 1.8);
    const float co = float(std::cos(angle));
    const float si = float(std::sin(angle));
    const QMatrix4x4 hue(
        red + co * (1 - red) - si * red, green - co * green - si * green, blue - co * blue + si * (1 - blue), 0,
        red - co * red + si * 0.143f, green + co * (1 - green) + si * 0.140f, blue - co * blue - si * 0.283f, 0,
        red - co * red - si * (1 - red), green - co * green + si * green, blue + co * (1 - blue) + si * blue, 0,
        0, 0, 0, 1);
    return hue * saturation * tone * temperature * cast * blacks;
}
