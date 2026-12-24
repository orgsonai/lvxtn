#pragma once

#include "MediaInfo.h"

#include <QJsonObject>
#include <QString>

#include <optional>

// 一度調べた曲の情報と音量を覚えておく。ファイルが変わっていたら使わない
class TrackCache
{
public:
    explicit TrackCache(const QString &file); // 空なら保存しない
    ~TrackCache();

    std::optional<MediaInfo> info(const QString &path) const;
    // part は、ファイルの一部だけを測った時の範囲の名前。全体なら空
    std::optional<Loudness::Track> loudness(const QString &path, const QString &part = {}) const;
    void setInfo(const QString &path, const MediaInfo &info);
    void setLoudness(const QString &path, const Loudness::Track &track, const QString &part = {});
    void save();

private:
    QJsonObject entry(const QString &path, const QString &part = {}) const;
    void store(const QString &path, QJsonObject values, const QString &part = {});

    QString m_file;
    QJsonObject m_entries;
    bool m_changed = false;
};
