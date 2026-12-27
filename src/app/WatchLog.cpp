#include "WatchLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace {
constexpr int most = 500;           // 覚えておく本数。古いものから忘れる
constexpr double shortest = 60;     // これより短い動画は、いつも頭から
constexpr double beginning = 10;    // ここまでなら、見始めたばかり
} // namespace

WatchLog::WatchLog(const QString &file)
    : m_file(file)
{
}

QJsonObject WatchLog::read() const
{
    QFile in(m_file);
    return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
}

double WatchLog::at(const QString &path) const
{
    return std::max(0.0, read().value(path).toObject().value(QLatin1String("at")).toDouble());
}

void WatchLog::note(const QString &path, double position, double duration)
{
    if (path.isEmpty() || duration <= 0)
        return;
    QJsonObject entries = read();
    // 終わりの 3%（最大 3 分）は、エンドロールなので見終わったことにする
    const double ending = duration - std::min(180.0, duration * 0.03);
    if (duration < shortest || position < beginning || position >= ending) {
        if (!entries.contains(path))
            return;
        entries.remove(path);
        write(entries);
        return;
    }
    if (std::abs(entries.value(path).toObject().value(QLatin1String("at")).toDouble() - position) < 0.5)
        return;
    entries.insert(path, QJsonObject{{QLatin1String("at"), position},
                                       {QLatin1String("when"), QDateTime::currentSecsSinceEpoch()}});
    if (entries.size() > most) {
        QString oldest;
        double when = 0;
        for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
            const double seen = it.value().toObject().value(QLatin1String("when")).toDouble();
            if (it.key() != path && (oldest.isEmpty() || seen < when)) {
                oldest = it.key();
                when = seen;
            }
        }
        entries.remove(oldest);
    }
    write(entries);
}

void WatchLog::clear()
{
    QFile::remove(m_file);
}

void WatchLog::write(const QJsonObject &entries)
{
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(entries).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
