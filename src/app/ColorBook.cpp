#include "ColorBook.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <utility>

namespace {
const QString kNames = QStringLiteral("names");
const QString kFiles = QStringLiteral("files");
} // namespace

ColorBook::ColorBook(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    m_entries = read();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &ColorBook::write);
}

QJsonObject ColorBook::read() const
{
    QFile in(m_file);
    return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
}

ColorBook::~ColorBook()
{
    if (m_later.isActive())
        write();
}

QStringList ColorBook::names() const
{
    return m_entries.value(kNames).toObject().keys();
}

QVariantMap ColorBook::named(const QString &name) const
{
    return m_entries.value(kNames).toObject().value(name).toObject().toVariantMap();
}

QString ColorBook::nameOf(const QVariantMap &values) const
{
    const QJsonObject wanted = QJsonObject::fromVariantMap(values);
    const QJsonObject all = m_entries.value(kNames).toObject();
    for (auto it = all.begin(); it != all.end(); ++it) {
        if (it.value().toObject() == wanted)
            return it.key();
    }
    return {};
}

void ColorBook::save(const QString &name, const QVariantMap &values)
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        return;
    QJsonObject all = m_entries.value(kNames).toObject();
    all.insert(clean, QJsonObject::fromVariantMap(values));
    m_entries.insert(kNames, all);
    m_dirty.insert({kNames, clean});
    write();
    emit namesChanged();
}

void ColorBook::remove(const QString &name)
{
    QJsonObject all = m_entries.value(kNames).toObject();
    all.remove(name);
    m_entries.insert(kNames, all);
    m_dirty.insert({kNames, name});
    write();
    emit namesChanged();
}

QVariantMap ColorBook::of(const QString &path) const
{
    return m_entries.value(kFiles).toObject().value(path).toObject().toVariantMap();
}

void ColorBook::keep(const QString &path, const QVariantMap &values)
{
    QJsonObject all = m_entries.value(kFiles).toObject();
    const QJsonObject wanted = QJsonObject::fromVariantMap(values);
    if (path.isEmpty() || all.value(path).toObject() == wanted)
        return;
    if (wanted.isEmpty())
        all.remove(path);
    else
        all.insert(path, wanted);
    m_entries.insert(kFiles, all);
    m_dirty.insert({kFiles, path});
    m_later.start();
}

void ColorBook::write()
{
    m_later.stop();
    // 自分が変えた分だけを、今のファイルへ入れる。別の窓（別に動いている lvxtn）が書いた分は消さない
    QJsonObject saved = read();
    for (const auto &[part, key] : std::exchange(m_dirty, {})) {
        QJsonObject all = saved.value(part).toObject();
        const QJsonValue value = m_entries.value(part).toObject().value(key);
        if (value.isUndefined())
            all.remove(key);
        else
            all.insert(key, value);
        saved.insert(part, all);
    }
    m_entries = saved;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(m_entries).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
