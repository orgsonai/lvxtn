#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

// 覚えておく色。名前を付けて残したものと、ファイルごとのもの。
// 色は ColorState::values の形で受け渡しする
class ColorBook : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)

public:
    explicit ColorBook(const QString &file, QObject *parent = nullptr);
    ~ColorBook() override;

    QStringList names() const;
    Q_INVOKABLE QVariantMap named(const QString &name) const;
    Q_INVOKABLE QString nameOf(const QVariantMap &values) const; // 同じ色の名前。無ければ空
    Q_INVOKABLE void save(const QString &name, const QVariantMap &values);
    Q_INVOKABLE void remove(const QString &name);

    // 覚えていなければ空。空の色を渡すと忘れる
    Q_INVOKABLE QVariantMap of(const QString &path) const;
    Q_INVOKABLE void keep(const QString &path, const QVariantMap &values);

signals:
    void namesChanged();

private:
    QJsonObject read() const;
    void write();

    QString m_file;
    QJsonObject m_entries; // {names: {名前: 色}, files: {場所: 色}}
    QSet<std::pair<QString, QString>> m_dirty; // まだ書いていない所
    QTimer m_later;        // つまみを動かしている間、何度も書かない
};
