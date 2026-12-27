#include "SectionBook.h"

#include "SectionSearch.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>

namespace {
QString stamp(const QString &path)
{
    const QFileInfo info(path);
    return QStringLiteral("%1-%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}
} // namespace

SectionBook::SectionBook(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    m_pool.setLimit(1);
    load();
}

void SectionBook::load()
{
    QFile in(m_file);
    if (in.open(QIODevice::ReadOnly))
        m_entries = QJsonDocument::fromJson(in.readAll()).object();
}

QVariantMap SectionBook::read(const QString &path) const
{
    const QJsonObject entry = m_entries.value(path).toObject();
    const QJsonObject found = entry.value(QLatin1String("found")).toObject();
    // 見つけた区切りは、中身が変わったら使わない。手で直したものは残す
    const bool searched = !found.isEmpty() && found.value(QLatin1String("stamp")).toString() == stamp(path);
    const bool own = entry.contains(QLatin1String("own"));
    const QJsonArray rows = own ? entry.value(QLatin1String("own")).toArray()
        : searched ? found.value(QLatin1String("sections")).toArray() : QJsonArray();
    return {{QStringLiteral("origin"), own ? QStringLiteral("own") : rows.isEmpty() ? QString() : QStringLiteral("found")},
            {QStringLiteral("sections"), rows.toVariantList()},
            {QStringLiteral("searched"), searched}};
}

void SectionBook::keep(const QString &path, const QVariantList &sections)
{
    change(path, QStringLiteral("own"), QJsonArray::fromVariantList(sections));
}

void SectionBook::forget(const QString &path)
{
    change(path, QStringLiteral("own"), QJsonValue::Undefined);
}

void SectionBook::search(const QString &path, double duration, bool sound)
{
    if (m_tasks.contains(path) || duration <= 0 || !QFileInfo(path).isFile())
        return;
    m_searching.insert(path, 0.0);
    const int id = m_pool.add(this, QStringLiteral("ffmpeg"), SectionSearch::arguments(path),
        [this, path, duration, sound, mark = stamp(path)](const TaskPool::Result &result) {
            finish(path);
            if (!result.ok) {
                emit failed(path, result.missing ? tr("ffmpeg が見つかりません。FFmpeg を入れてください。")
                                                 : tr("区切りを探せませんでした。"));
                return;
            }
            QJsonArray rows;
            const QList<Section> found = SectionSearch::parse(result.log, duration, sound);
            for (const Section &section : found)
                rows.append(QJsonObject{{QStringLiteral("start"), section.start}, {QStringLiteral("title"), section.title}});
            change(path, QStringLiteral("found"),
                   QJsonObject{{QStringLiteral("stamp"), mark}, {QStringLiteral("sections"), rows}});
            emit searched(path, int(found.size()));
        },
        [this, path, duration](const QByteArray &output) {
            const double done = std::clamp(SectionSearch::progress(output) / duration, 0.0, 1.0);
            if (done - m_searching.value(path).toDouble() < 0.01)
                return;
            m_searching.insert(path, done);
            emit searchingChanged();
        });
    m_tasks.insert(path, id);
    emit searchingChanged();
}

void SectionBook::cancel(const QString &path)
{
    if (!m_tasks.contains(path))
        return;
    m_pool.cancel(m_tasks.value(path));
    finish(path);
}

void SectionBook::finish(const QString &path)
{
    m_tasks.remove(path);
    m_searching.remove(path);
    emit searchingChanged();
}

void SectionBook::change(const QString &path, const QString &key, const QJsonValue &value)
{
    load(); // 別の窓（別に動いている lvxtn）が足した分を消さない
    QJsonObject entry = m_entries.value(path).toObject();
    entry.insert(key, value); // Undefined なら消える
    if (entry.isEmpty())
        m_entries.remove(path);
    else
        m_entries.insert(path, entry);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(m_entries).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
