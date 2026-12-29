#include "MediaInfo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringConverter>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

// 札の名前は形式によって大文字だったり小文字だったりする
QString tag(const QJsonObject &tags, const char *name)
{
    for (auto it = tags.begin(); it != tags.end(); ++it) {
        if (it.key().compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return MediaInfo::mend(it.value().toString()).remove(QChar::ReplacementCharacter).trimmed();
    }
    return {};
}

std::optional<QString> shiftJis(const QByteArray &bytes)
{
    for (const char *name : {"windows-31j", "Shift_JIS"}) {
        QStringDecoder decoder(name);
        if (!decoder.isValid())
            continue; // この環境の Qt が知らない文字コード
        const QString text = decoder(bytes);
        const bool odd = std::any_of(text.begin(), text.end(), [](QChar c) {
            return c == QChar::ReplacementCharacter || c.category() == QChar::Other_PrivateUse || (c.unicode() >= 0x80 && c.unicode() < 0xa0);
        });
        if (!decoder.hasError() && !odd)
            return text;
    }
    return std::nullopt;
}

// ffprobe は、UTF-8 でない文字もそのまま出す。そこだけ直して、JSON として読めるようにする
QByteArray readable(const QByteArray &json)
{
    if (json.isValidUtf8())
        return json;
    QByteArray all;
    for (qsizetype i = 0; i < json.size(); ++i) {
        if (json[i] != '"') {
            all += json[i];
            continue;
        }
        QByteArray word; // 中の \ は、1 バイトずつ付いている
        for (++i; i < json.size() && json[i] != '"'; ++i) {
            if (json[i] != '\\' || i + 1 >= json.size()) {
                word += json[i];
                continue;
            }
            switch (const char next = json[++i]) {
            case 'n': word += '\n'; break;
            case 'r': word += '\r'; break;
            case 't': word += '\t'; break;
            case 'b': word += '\b'; break;
            case 'f': word += '\f'; break;
            case 'u': word += char(json.mid(i + 1, 4).toInt(nullptr, 16)); i += 4; break; // 制御文字だけに使われる
            default: word += next;
            }
        }
        const QByteArray one = QJsonDocument(QJsonArray{MediaInfo::text(word)}).toJson(QJsonDocument::Compact);
        all += one.mid(1, one.size() - 2);
    }
    return all;
}

} // namespace

QString MediaInfo::text(const QByteArray &bytes)
{
    if (bytes.isValidUtf8())
        return mend(QString::fromUtf8(bytes));
    return shiftJis(bytes).value_or(QString::fromUtf8(bytes));
}

QString MediaInfo::mend(const QString &text)
{
    // 本当は UTF-8 や Shift_JIS なのに、欧文（Latin-1）と書かれたもの。1 バイトが 1 文字になっている。
    // 0x80〜0x9f は欧文の文には出てこないので、「é」などの入った普通の名前は触らない
    const auto count = [&text](auto test) { return std::count_if(text.begin(), text.end(), test); };
    if (count([](QChar c) { return c.unicode() > 0xff; }) || !count([](QChar c) { return c.unicode() >= 0x80; }))
        return text;
    const QByteArray bytes = text.toLatin1();
    if (bytes.isValidUtf8())
        return QString::fromUtf8(bytes);
    if (!count([](QChar c) { return c.unicode() >= 0x80 && c.unicode() < 0xa0; }))
        return text;
    const auto found = shiftJis(bytes);
    const bool japanese = found && std::count_if(found->begin(), found->end(), [](QChar c) { return c.unicode() >= 0x3000; }) > 1;
    return japanese ? *found : text;
}

QStringList MediaInfo::probeArguments(const QString &path)
{
    return {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
            QStringLiteral("format=duration,bit_rate:format_tags:stream=codec_type,codec_name,bit_rate,sample_fmt,sample_rate,channels,bits_per_raw_sample,width,height,color_space,color_transfer:stream_tags:"
                           "stream_disposition=attached_pic"),
            // 読めない文字を「�」に替えさせず、こちらで直す
            QStringLiteral("-of"), QStringLiteral("json=string_validation=ignore"), QStringLiteral("file:") + path};
}

std::optional<MediaInfo> MediaInfo::parseProbe(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(readable(json)).object();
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
            // Opus などは、ファイル全体の量しか分からない
            double rate = stream.value(QLatin1String("bit_rate")).toString().toDouble();
            if (rate <= 0)
                rate = format.value(QLatin1String("bit_rate")).toString().toDouble();
            info.bitrate = int(std::lround(rate / 1000));
            info.rate = stream.value(QLatin1String("sample_rate")).toString().toInt();
            info.channels = stream.value(QLatin1String("channels")).toInt();
            const QString sample = stream.value(QLatin1String("sample_fmt")).toString();
            const int raw = stream.value(QLatin1String("bits_per_raw_sample")).toString().toInt();
            if (sample.startsWith(QLatin1Char('s')))
                info.bits = raw > 0 ? raw : sample.startsWith(QLatin1String("s16")) ? 16 : 24;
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
    const QJsonObject root = QJsonDocument::fromJson(readable(json)).object();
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
            const QString text = mend(it.value().toString());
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
