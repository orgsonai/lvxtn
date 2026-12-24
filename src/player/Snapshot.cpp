#include "Snapshot.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItemGrabResult>
#include <QStandardPaths>

QString Snapshot::newPath(const QString &source, double seconds)
{
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/lvxtn"));
    if (!dir.mkpath(QStringLiteral(".")))
        return {};
    QString name = QFileInfo(source).completeBaseName();
    if (seconds >= 0) {
        const auto ms = qint64(seconds * 1000);
        name += QStringLiteral(" %1-%2-%3.%4")
                    .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
                    .arg(ms / 60000 % 60, 2, 10, QLatin1Char('0'))
                    .arg(ms / 1000 % 60, 2, 10, QLatin1Char('0'))
                    .arg(ms % 1000, 3, 10, QLatin1Char('0'));
    }
    QString path = dir.absoluteFilePath(name + QStringLiteral(".png"));
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = dir.absoluteFilePath(QStringLiteral("%1 (%2).png").arg(name).arg(i));
    return path;
}

void Snapshot::take(QQuickItem *item, const QString &path)
{
    const auto result = item && !path.isEmpty() ? item->grabToImage() : nullptr;
    if (!result) {
        emit done(path, false);
        return;
    }
    connect(result.data(), &QQuickItemGrabResult::ready, this, [this, result, path] {
        const QImage image = result->image();
        const bool ok = !image.isNull() && image.save(path);
        if (ok)
            QGuiApplication::clipboard()->setImage(image);
        emit done(path, ok);
    });
}
