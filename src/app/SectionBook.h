#pragma once

#include "TaskPool.h"

#include <QJsonObject>
#include <QObject>
#include <QVariantMap>

// 動画の外で覚える区切り。手で直したものと、自動で見つけたもの。動画のファイルには書かない
class SectionBook : public QObject
{
    Q_OBJECT
    // 調べている動画: {場所: 進み具合 0〜1}
    Q_PROPERTY(QVariantMap searching READ searching NOTIFY searchingChanged)

public:
    explicit SectionBook(const QString &file, QObject *parent = nullptr);

    QVariantMap searching() const { return m_searching; }

    // {origin: "own"（手で直した）/ "found"（見つけた）/ ""、sections: [{start, title}]、
    //  searched: 調べたことがある}
    Q_INVOKABLE QVariantMap read(const QString &path) const;
    Q_INVOKABLE void keep(const QString &path, const QVariantList &sections);
    Q_INVOKABLE void forget(const QString &path); // 手で直した分だけ
    Q_INVOKABLE void search(const QString &path, double duration, bool sound);
    Q_INVOKABLE void cancel(const QString &path);

signals:
    void searchingChanged();
    void searched(const QString &path, int count);
    void failed(const QString &path, const QString &reason);

private:
    void load();
    void change(const QString &path, const QString &key, const QJsonValue &value);
    void finish(const QString &path);

    QString m_file;
    QJsonObject m_entries;
    QVariantMap m_searching;
    QHash<QString, int> m_tasks;
    TaskPool m_pool; // 曲の変換とは別に、1 本ずつ
};
