#include "CubeLut.h"

#include <QCoreApplication>
#include <QFile>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kLargest = 128;          // 1 辺。横に並べた絵の幅が 16384 で、GPU の上限に収まる
constexpr int kLargestFlat = 65536;
constexpr qint64 kLargestFile = 256LL * 1024 * 1024;

} // namespace

CubeLut CubeLut::load(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > kLargestFile) {
        CubeLut failed;
        failed.m_error = QCoreApplication::translate("CubeLut", "ファイルを読めません");
        return failed;
    }
    return parse(file.readAll());
}

CubeLut CubeLut::parse(const QByteArray &text)
{
    const auto fail = [](const QString &reason) {
        CubeLut failed;
        failed.m_error = reason;
        return failed;
    };
    CubeLut lut;
    int solid = 0;
    int flat = 0;
    const QList<QByteArray> lines = text.split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.simplified();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const QList<QByteArray> parts = line.split(' ');
        const auto number = [&](int i, bool *ok) { return parts.value(i).toFloat(ok); };
        bool a = false, b = false, c = false;
        const QByteArray &word = parts.first();
        if (word == "LUT_3D_SIZE") {
            solid = parts.value(1).toInt();
        } else if (word == "LUT_1D_SIZE") {
            flat = parts.value(1).toInt();
        } else if (word == "DOMAIN_MIN" || word == "DOMAIN_MAX") {
            const QVector3D value(number(1, &a), number(2, &b), number(3, &c));
            if (!a || !b || !c)
                return fail(QCoreApplication::translate("CubeLut", "書き方が決まりと違います"));
            (word == "DOMAIN_MIN" ? lut.m_low : lut.m_high) = value;
        } else if (word == "LUT_3D_INPUT_RANGE" || word == "LUT_1D_INPUT_RANGE") {
            const float low = number(1, &a), high = number(2, &b);
            if (!a || !b)
                return fail(QCoreApplication::translate("CubeLut", "書き方が決まりと違います"));
            lut.m_low = {low, low, low};
            lut.m_high = {high, high, high};
        } else {
            const QVector3D value(number(0, &a), number(1, &b), number(2, &c));
            if (a && b && c && parts.size() == 3 && std::isfinite(value.length()))
                lut.m_values << value;
            else if (!lut.m_values.isEmpty())
                return fail(QCoreApplication::translate("CubeLut", "書き方が決まりと違います")); // 題名など、知らない行は数字の前だけにある
        }
    }
    if (solid > 0 && flat > 0)
        return fail(QCoreApplication::translate("CubeLut", "1D と 3D を合わせた形には、まだ対応していません"));
    lut.m_flat = flat > 0;
    lut.m_size = lut.m_flat ? flat : solid;
    if (lut.m_size < 2 || lut.m_size > (lut.m_flat ? kLargestFlat : kLargest))
        return fail(QCoreApplication::translate("CubeLut", "LUT のファイルではないか、大きさに対応していません"));
    const qsizetype wanted = lut.m_flat ? lut.m_size : qsizetype(lut.m_size) * lut.m_size * lut.m_size;
    if (lut.m_values.size() != wanted)
        return fail(QCoreApplication::translate("CubeLut", "数字の数が足りないか、多すぎます"));
    for (int i = 0; i < 3; ++i) {
        if (!(lut.m_high[i] > lut.m_low[i]))
            return fail(QCoreApplication::translate("CubeLut", "書き方が決まりと違います"));
    }
    return lut;
}

QVector3D CubeLut::at(QVector3D color) const
{
    if (!valid())
        return color;
    int low[3];
    int high[3];
    float part[3];
    for (int i = 0; i < 3; ++i) {
        const float place = std::clamp((color[i] - m_low[i]) / (m_high[i] - m_low[i]), 0.0f, 1.0f) * float(m_size - 1);
        low[i] = int(place);
        high[i] = std::min(low[i] + 1, m_size - 1);
        part[i] = place - float(low[i]);
    }
    if (m_flat) {
        QVector3D result;
        for (int i = 0; i < 3; ++i)
            result[i] = m_values[low[i]][i] * (1 - part[i]) + m_values[high[i]][i] * part[i];
        return result;
    }
    // 赤が一番速く変わる並び。周りの 8 つから、近さに合わせて混ぜる
    QVector3D result;
    for (int corner = 0; corner < 8; ++corner) {
        float weight = 1;
        qsizetype index = 0;
        for (int i = 2; i >= 0; --i) {
            const bool up = corner & (1 << i);
            weight *= up ? part[i] : 1 - part[i];
            index = index * m_size + (up ? high[i] : low[i]);
        }
        result += m_values[index] * weight;
    }
    return result;
}

int CubeLut::stripSize() const
{
    return m_flat ? 64 : m_size;
}

QImage CubeLut::strip() const
{
    if (!valid())
        return {};
    const int n = stripSize();
    const auto byte = [](float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    QImage image(n * n, n, QImage::Format_RGB32);
    for (int g = 0; g < n; ++g) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(g));
        for (int b = 0; b < n; ++b) {
            for (int r = 0; r < n; ++r) {
                const QVector3D c = at(QVector3D(float(r), float(g), float(b)) / float(n - 1));
                line[b * n + r] = qRgb(byte(c.x()), byte(c.y()), byte(c.z()));
            }
        }
    }
    return image;
}
