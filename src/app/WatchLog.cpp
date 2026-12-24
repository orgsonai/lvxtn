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
    QFile in(m_file);
    if (in.open(QIODevice::ReadOnly))
        m_entries = QJsonDocument::fromJson(in.readAll()).object();
}

double WatchLog::at(const QString &path) const
{
    return std::max(0.0, m_entries.value(path).toObject().value(QLatin1String("at")).toDouble());
}

void WatchLog::note(const QString &path, double position, double duration)
{
    if (path.isEmpty() || duration <= 0)
        return;
    // 終わりの 3%（最大 3 分）は、エンドロールなので見終わったことにする
    const double ending = duration - std::min(180.0, duration * 0.03);
    if (duration < shortest || position < beginning || position >= ending) {
        if (!m_entries.contains(path))
            return;
        m_entries.remove(path);
        save();
        return;
    }
    if (std::abs(at(path) - position) < 0.5)
        return;
    m_entries.insert(path, QJsonObject{{QLatin1String("at"), position},
                                       {QLatin1String("when"), QDateTime::currentSecsSinceEpoch()}});
    if (m_entries.size() > most) {
        QString oldest;
        double when = 0;
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
            const double seen = it.value().toObject().value(QLatin1String("when")).toDouble();
            if (it.key() != path && (oldest.isEmpty() || seen < when)) {
                oldest = it.key();
                when = seen;
            }
        }
        m_entries.remove(oldest);
    }
    save();
}

void WatchLog::clear()
{
    m_entries = {};
    QFile::remove(m_file);
}

void WatchLog::save()
{
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(m_entries).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
