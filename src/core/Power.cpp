#include "Power.h"

#include <QDir>
#include <QFile>

namespace Power {

bool onBattery(const QString &root)
{
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll().trimmed()) : QString();
    };
    for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString at = root + QLatin1Char('/') + name + QLatin1Char('/');
        if (read(at + QStringLiteral("type")) == QLatin1String("Battery") && read(at + QStringLiteral("scope")) != QLatin1String("Device")
            && read(at + QStringLiteral("status")) == QLatin1String("Discharging"))
            return true;
    }
    return false;
}

} // namespace Power
