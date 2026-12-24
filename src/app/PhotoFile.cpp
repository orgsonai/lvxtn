#include "PhotoFile.h"

#include "Apng.h"

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>

#include <algorithm>

namespace {

QByteArray encode(QImage image, const QString &format, int quality)
{
    if (format == QLatin1String("jpeg") && image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white); // JPEG は透けを持てない
        flat.setColorSpace(image.colorSpace());
        QPainter(&flat).drawImage(0, 0, image);
        image = flat;
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, format.toLatin1());
    if (format != QLatin1String("png"))
        writer.setQuality(quality);
    writer.setOptimizedWrite(true);
    return writer.write(image) ? bytes : QByteArray();
}

} // namespace

QImage PhotoFile::load(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const QImage image = reader.read();
    if (image.isNull() && error)
        *error = reader.errorString();
    return image;
}

QByteArray PhotoFile::readAll(const QString &path)
{
    QFile in(path);
    return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}

QString PhotoFile::suffixOf(const QString &format)
{
    return format == QLatin1String("jpeg") ? QStringLiteral("jpg") : format;
}

bool PhotoFile::animated(const QString &path)
{
    if (Apng::moves(path))
        return true;
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    return reader.supportsAnimation() && reader.imageCount() > 1;
}

QString PhotoFile::formatFor(const QString &source, const QString &wanted)
{
    QString format = wanted.isEmpty() ? QString::fromLatin1(QImageReader::imageFormat(source)) : wanted;
    if (format == QLatin1String("jpg"))
        format = QStringLiteral("jpeg");
    static const QStringList known{QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"), QStringLiteral("avif"),
                                   QStringLiteral("bmp"), QStringLiteral("tiff")};
    return known.contains(format) && QImageWriter::supportedImageFormats().contains(format.toLatin1()) ? format : QStringLiteral("png");
}

PhotoFile::Options PhotoFile::options(const QVariantMap &chosen, const QString &source)
{
    const QString keep = chosen.value(QStringLiteral("keep")).toString();
    Options options;
    options.format = formatFor(source, chosen.value(QStringLiteral("format")).toString());
    options.quality = std::clamp(chosen.value(QStringLiteral("quality"), 92).toInt(), 1, 100);
    options.keep = keep == QLatin1String("none") ? Exif::Keep::None
        : keep == QLatin1String("noPlace") ? Exif::Keep::NoPlace : Exif::Keep::All;
    return options;
}

QByteArray PhotoFile::make(const QString &source, const PhotoEdit &edit, const Options &options, QString *error)
{
    const QByteArray file = readAll(source);
    QByteArray out;
    if (options.format == QLatin1String("jpeg") && (edit.onlyTurned() || edit.empty()))
        out = Exif::turnJpeg(file, edit.turns, edit.flipH, edit.flipV, options.keep); // 絵には触らない
    if (out.isEmpty()) {
        const QImage image = edit.render(load(source, error));
        if (!image.isNull()) {
            out = Exif::insert(encode(image, options.format, options.quality),
                               Exif::forNewPicture(Exif::read(file), options.keep, image.size()));
        }
    }
    if (out.isEmpty() && error->isEmpty())
        *error = QCoreApplication::translate("PhotoFile", "この形式では書けませんでした。");
    return out;
}
