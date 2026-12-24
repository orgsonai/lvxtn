#pragma once

#include <QJsonObject>
#include <QString>

// 動画をどこまで見たか。見始めたばかりのものと、ほぼ見終わったものは覚えない
class WatchLog
{
public:
    explicit WatchLog(const QString &file);

    double at(const QString &path) const; // 続きの秒。無ければ 0
    void note(const QString &path, double position, double duration);
    void clear();

private:
    void save();

    QString m_file;
    QJsonObject m_entries;
};
