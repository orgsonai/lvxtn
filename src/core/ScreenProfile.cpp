#include "ScreenProfile.h"

#include <QColorSpace>
#include <QColorTransform>
#include <QCoreApplication>
#include <QFile>

namespace ScreenProfile {

namespace {

QColorSpace read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024 * 1024)
        return {};
    return QColorSpace::fromIccProfile(file.readAll());
}

// 印刷用や、読み取り機のファイルでは、画面の色を作れない
bool usable(const QColorSpace &space)
{
    return space.isValidTarget() && space.colorModel() == QColorSpace::ColorModel::Rgb;
}

} // namespace

QString problem(const QString &path)
{
    return usable(read(path)) ? QString()
                              : QCoreApplication::translate("ScreenProfile", "モニター用の色のファイルとして読めません: %1").arg(path);
}

QImage strip(const QString &path)
{
    const QColorSpace space = read(path);
    if (!usable(space))
        return {};
    const QColorTransform change = QColorSpace(QColorSpace::SRgb).transformationToColorSpace(space);
    const auto level = [](int step) { return quint16(step * 65535 / (side - 1)); };
    QImage image(side * side, side, QImage::Format_RGB32);
    for (int g = 0; g < side; ++g) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(g));
        for (int b = 0; b < side; ++b) {
            for (int r = 0; r < side; ++r)
                line[b * side + r] = change.map(QRgba64::fromRgba64(level(r), level(g), level(b), 65535)).toArgb32();
        }
    }
    return image;
}

} // namespace ScreenProfile
