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
    // 別の窓（別に動いている lvxtn）も書くので、手元に持たず、毎回読む
    QJsonObject read() const;
    void write(const QJsonObject &entries);

    QString m_file;
};
