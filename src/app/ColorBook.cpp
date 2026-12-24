#include "ColorBook.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

namespace {
const QString kNames = QStringLiteral("names");
const QString kFiles = QStringLiteral("files");
} // namespace

ColorBook::ColorBook(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    QFile in(m_file);
    if (in.open(QIODevice::ReadOnly))
        m_entries = QJsonDocument::fromJson(in.readAll()).object();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &ColorBook::write);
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
    write();
    emit namesChanged();
}

void ColorBook::remove(const QString &name)
{
    QJsonObject all = m_entries.value(kNames).toObject();
    all.remove(name);
    m_entries.insert(kNames, all);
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
    m_later.start();
}

void ColorBook::write()
{
    m_later.stop();
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(m_entries).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
