#include "MediaInfo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <cmath>
#include <limits>
#include <utility>

namespace {

// 札の名前は形式によって大文字だったり小文字だったりする
QString tag(const QJsonObject &tags, const char *name)
{
    for (auto it = tags.begin(); it != tags.end(); ++it) {
        if (it.key().compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return it.value().toString().trimmed();
    }
    return {};
}

} // namespace

QStringList MediaInfo::probeArguments(const QString &path)
{
    return {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
            QStringLiteral("format=duration:format_tags:stream=codec_type,codec_name,width,height,color_space,color_transfer:stream_tags:"
                           "stream_disposition=attached_pic"),
            QStringLiteral("-of"), QStringLiteral("json"), QStringLiteral("file:") + path};
}

std::optional<MediaInfo> MediaInfo::parseProbe(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject format = root.value(QLatin1String("format")).toObject();
    const QJsonArray streams = root.value(QLatin1String("streams")).toArray();
    if (streams.isEmpty())
        return std::nullopt;

    MediaInfo info;
    info.duration = format.value(QLatin1String("duration")).toString().toDouble();
    QJsonObject streamTags;
    for (const QJsonValue &value : streams) {
        const QJsonObject stream = value.toObject();
        const QString type = stream.value(QLatin1String("codec_type")).toString();
        if (type == QLatin1String("audio") && !info.hasAudio) {
            info.hasAudio = true;
            info.codec = stream.value(QLatin1String("codec_name")).toString();
            streamTags = stream.value(QLatin1String("tags")).toObject();
        } else if (type == QLatin1String("subtitle")) {
            info.subtitles << stream.value(QLatin1String("codec_name")).toString();
        } else if (type == QLatin1String("video")) {
            const QJsonObject disposition = stream.value(QLatin1String("disposition")).toObject();
            if (disposition.value(QLatin1String("attached_pic")).toInt()) {
                info.hasCover = true;
            } else if (!info.hasVideo) {
                info.hasVideo = true;
                const QString transfer = stream.value(QLatin1String("color_transfer")).toString();
                if (transfer == QLatin1String("smpte2084") || transfer == QLatin1String("arib-std-b67"))
                    info.hdr = transfer;
                const QString space = stream.value(QLatin1String("color_space")).toString();
                const int width = stream.value(QLatin1String("width")).toInt(), height = stream.value(QLatin1String("height")).toInt();
                if (space == QLatin1String("gbr")) {
                    info.assumedColor = QStringLiteral("bt709"); // 画面を録ったものなど。変換で初めて YUV になる
                } else if (space.isEmpty() || space == QLatin1String("unknown")) {
                    // libmpv と同じ分け方
                    info.assumedColor = width >= 1280 || height > 576 ? QStringLiteral("bt709")
                        : height == 576                               ? QStringLiteral("bt470bg")
                                                                      : QStringLiteral("smpte170m");
                }
            }
        }
    }

    // Opus と Vorbis は、曲名などを音の流れの側に持つ
    const QJsonObject formatTags = format.value(QLatin1String("tags")).toObject();
    const auto read = [&](const char *name) {
        const QString value = tag(formatTags, name);
        return value.isEmpty() ? tag(streamTags, name) : value;
    };
    info.title = read("title");
    info.artist = read("artist");
    info.album = read("album");
    info.track = read("track");
    info.albumArtist = read("album_artist");
    if (info.albumArtist.isEmpty())
        info.albumArtist = read("albumartist");
    info.disc = read("disc");
    if (info.disc.isEmpty())
        info.disc = read("discnumber");
    return info;
}

QString MediaInfo::parseLyrics(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    QList<QJsonObject> places{root.value(QLatin1String("format")).toObject().value(QLatin1String("tags")).toObject()};
    for (const QJsonValue &stream : root.value(QLatin1String("streams")).toArray())
        places << stream.toObject().value(QLatin1String("tags")).toObject();
    QString found;
    for (const QJsonObject &tags : std::as_const(places)) {
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            // MP3 は「lyrics-jpn」のように、後ろに言葉の種類が付く
            const QString key = it.key().toLower();
            if (key != QLatin1String("lyrics") && !key.startsWith(QLatin1String("lyrics-"))
                && key != QLatin1String("unsyncedlyrics") && key != QLatin1String("syncedlyrics"))
                continue;
            const QString text = it.value().toString();
            if (text.trimmed().isEmpty())
                continue;
            if (text.contains(QRegularExpression(QStringLiteral(R"(\[\d+:\d\d)"))))
                return text; // 時刻の付いた方を優先する
            if (found.isEmpty())
                found = text;
        }
    }
    return found;
}

QStringList MediaInfo::rangeArguments(double start, double end)
{
    QStringList a;
    if (start > 0)
        a << QStringLiteral("-ss") << QString::number(start, 'f', 3);
    if (end > start)
        a << QStringLiteral("-t") << QString::number(end - start, 'f', 3);
    return a;
}

QStringList MediaInfo::loudnessArguments(const QString &path, double start, double end)
{
    return QStringList{QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-nostats")}
        + rangeArguments(start, end) + QStringList{
            QStringLiteral("-i"), QStringLiteral("file:") + path,
            QStringLiteral("-map"), QStringLiteral("0:a:0"),
            QStringLiteral("-af"), QStringLiteral("ebur128=peak=true:framelog=quiet"),
            QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-")};
}

std::optional<Loudness::Track> MediaInfo::parseLoudness(const QByteArray &log)
{
    static const QRegularExpression integrated(QStringLiteral(R"(\bI:\s+(-?\d+(?:\.\d+)?|-inf|nan)\s+LUFS)"));
    static const QRegularExpression peak(QStringLiteral(R"(\bPeak:\s+(-?\d+(?:\.\d+)?|-inf|nan)\s+dBFS)"));
    const qsizetype summary = log.lastIndexOf("Integrated loudness:");
    if (summary < 0)
        return std::nullopt;
    const QString text = QString::fromUtf8(log.mid(summary));
    const auto i = integrated.match(text);
    const auto p = peak.match(text);
    if (!i.hasMatch() || !p.hasMatch())
        return std::nullopt;

    const auto number = [](const QString &word) {
        bool ok = false;
        const double value = word.toDouble(&ok);
        return ok && !std::isnan(value) ? value : -std::numeric_limits<double>::infinity();
    };
    Loudness::Track track;
    track.lufs = number(i.captured(1));
    track.truePeak = number(p.captured(1));
    return track;
}

std::optional<double> MediaInfo::parseProgress(const QByteArray &output)
{
    const qsizetype at = output.lastIndexOf("out_time_us=");
    if (at < 0)
        return std::nullopt;
    const qsizetype from = at + qsizetype(sizeof("out_time_us=") - 1);
    const qsizetype end = output.indexOf('\n', from);
    if (end < 0)
        return std::nullopt; // まだ途中までしか届いていない
    bool ok = false;
    const qlonglong us = output.mid(from, end - from).trimmed().toLongLong(&ok);
    return ok ? std::optional<double>(double(us) / 1e6) : std::nullopt;
}
