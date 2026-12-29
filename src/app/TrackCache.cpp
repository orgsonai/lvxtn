#include "TrackCache.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

TrackCache::TrackCache(const QString &file)
    : m_file(file)
{
    QFile in(m_file);
    if (!m_file.isEmpty() && in.open(QIODevice::ReadOnly))
        m_entries = QJsonDocument::fromJson(in.readAll()).object();
}

TrackCache::~TrackCache()
{
    save();
}

QJsonObject TrackCache::entry(const QString &path, const QString &part) const
{
    const QJsonObject found = m_entries.value(path + part).toObject();
    if (found.isEmpty() || found.value(QLatin1String("stamp")).toString() != stamp(path))
        return {};
    return found;
}

void TrackCache::store(const QString &path, QJsonObject values, const QString &part)
{
    values.insert(QLatin1String("stamp"), stamp(path));
    m_entries.insert(path + part, values);
    m_changed = true;
}

std::optional<MediaInfo> TrackCache::info(const QString &path) const
{
    const QJsonObject e = entry(path);
    // 音質も調べていなかった
    if (e.value(QLatin1String("audio")).toBool() && !e.contains(QLatin1String("bitrate")))
        return std::nullopt;
    // 前の版は、字幕や色の決まりを調べていなかった。動画だけ、もう一度調べる
    if (!e.contains(QLatin1String("codec"))
        || (e.value(QLatin1String("video")).toBool() && !e.contains(QLatin1String("color"))))
        return std::nullopt;
    MediaInfo info;
    // 前の版は、文字化けしたまま残していた
    info.title = MediaInfo::mend(e.value(QLatin1String("title")).toString());
    info.artist = MediaInfo::mend(e.value(QLatin1String("artist")).toString());
    info.album = MediaInfo::mend(e.value(QLatin1String("album")).toString());
    if ((info.title + info.artist + info.album).contains(QChar::ReplacementCharacter))
        return std::nullopt;
    info.track = e.value(QLatin1String("track")).toString();
    info.codec = e.value(QLatin1String("codec")).toString();
    info.duration = e.value(QLatin1String("duration")).toDouble();
    info.bitrate = e.value(QLatin1String("bitrate")).toInt();
    info.bits = e.value(QLatin1String("bits")).toInt();
    info.hasAudio = e.value(QLatin1String("audio")).toBool();
    info.hasVideo = e.value(QLatin1String("video")).toBool();
    info.hasCover = e.value(QLatin1String("cover")).toBool();
    info.hdr = e.value(QLatin1String("hdr")).toString();
    info.assumedColor = e.value(QLatin1String("color")).toString();
    const QString subtitles = e.value(QLatin1String("subtitles")).toString();
    info.subtitles = subtitles.isEmpty() ? QStringList() : subtitles.split(QLatin1Char(' '));
    return info;
}

void TrackCache::setInfo(const QString &path, const MediaInfo &info)
{
    QJsonObject e = entry(path);
    e.insert(QLatin1String("title"), info.title);
    e.insert(QLatin1String("artist"), info.artist);
    e.insert(QLatin1String("album"), info.album);
    e.insert(QLatin1String("track"), info.track);
    e.insert(QLatin1String("codec"), info.codec);
    e.insert(QLatin1String("duration"), info.duration);
    e.insert(QLatin1String("bitrate"), info.bitrate);
    e.insert(QLatin1String("bits"), info.bits);
    e.insert(QLatin1String("audio"), info.hasAudio);
    e.insert(QLatin1String("video"), info.hasVideo);
    e.insert(QLatin1String("cover"), info.hasCover);
    e.insert(QLatin1String("hdr"), info.hdr);
    e.insert(QLatin1String("color"), info.assumedColor);
    e.insert(QLatin1String("subtitles"), info.subtitles.join(QLatin1Char(' ')));
    store(path, e);
}

std::optional<Loudness::Track> TrackCache::loudness(const QString &path, const QString &part) const
{
    const QJsonObject e = entry(path, part);
    if (!e.contains(QLatin1String("lufs")))
        return std::nullopt;
    Loudness::Track track;
    track.lufs = e.value(QLatin1String("lufs")).toDouble();
    track.truePeak = e.value(QLatin1String("peak")).toDouble();
    return track;
}

void TrackCache::setLoudness(const QString &path, const Loudness::Track &track, const QString &part)
{
    QJsonObject e = entry(path, part);
    // JSON は無限を書けない。無音は十分に小さい数にする
    e.insert(QLatin1String("lufs"), std::max(-200.0, track.lufs));
    e.insert(QLatin1String("peak"), std::max(-200.0, track.truePeak));
    store(path, e, part);
}

void TrackCache::save()
{
    if (!m_changed || m_file.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (!out.open(QIODevice::WriteOnly))
        return;
    out.write(QJsonDocument(m_entries).toJson(QJsonDocument::Compact));
    if (out.commit())
        m_changed = false;
}
