#include "EncodePlan.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <utility>

namespace EncodePlan {

const QList<Format> &formats()
{
    const auto t = [](const char *s) { return QString::fromLatin1(s); };
    static const QList<Format> list{
        {t("flac"), t("FLAC"), t("flac"), t("flac"), t("flac"), true, true, {}, 0},
        {t("alac"), t("ALAC"), t("m4a"), t("alac"), t("ipod"), true, true, {}, 0},
        {t("wav"), t("WAV"), t("wav"), t("pcm_s16le"), t("wav"), true, false, {}, 0},
        {t("opus"), t("Opus"), t("opus"), t("libopus"), t("opus"), false, false, {96, 128, 160, 192, 256}, 160},
        {t("mp3"), t("MP3"), t("mp3"), t("libmp3lame"), t("mp3"), false, true, {128, 192, 256, 320}, 256},
        {t("aac"), t("AAC"), t("m4a"), t("aac"), t("ipod"), false, true, {128, 192, 256, 320}, 256},
        {t("vorbis"), t("Vorbis"), t("ogg"), t("libvorbis"), t("ogg"), false, false, {128, 192, 256, 320}, 192},
    };
    return list;
}

const Format &format(const QString &id)
{
    for (const Format &f : formats()) {
        if (f.id == id)
            return f;
    }
    return formats().first();
}

namespace {

bool losslessCodec(const QString &codec)
{
    static const QSet<QString> names{
        QStringLiteral("flac"), QStringLiteral("alac"), QStringLiteral("ape"), QStringLiteral("wavpack"),
        QStringLiteral("tta"), QStringLiteral("tak"), QStringLiteral("shorten"), QStringLiteral("wmalossless"),
        QStringLiteral("truehd"), QStringLiteral("mlp")};
    return names.contains(codec) || codec.startsWith(QLatin1String("pcm_"))
        || codec.startsWith(QLatin1String("dsd_"));
}

bool sameCodec(const QString &codec, const Format &target)
{
    if (target.id == QLatin1String("wav"))
        return codec.startsWith(QLatin1String("pcm_"));
    return codec == target.id;
}

// ファイル名に使えない文字を直し、長すぎる名前を切る（Linux は 255 バイトまで）
QString clean(QString name)
{
    for (QChar &c : name) {
        if (c == QLatin1Char('/'))
            c = QChar(0xff0f); // 全角の斜線
        else if (c.category() == QChar::Other_Control)
            c = QLatin1Char(' ');
    }
    name = name.simplified();
    while (name.startsWith(QLatin1Char('.')))
        name.remove(0, 1);
    // 拡張子・番号・途中の名前の分を残す
    while (name.toUtf8().size() > 220)
        name.chop(name.at(name.size() - 1).isLowSurrogate() ? 2 : 1);
    return name.trimmed();
}

QString number(double value)
{
    return QString::number(value, 'f', 2);
}

QStringList arguments(const Source &source, const Format &target, const Settings &settings, const QString &output)
{
    const auto t = [](const char *s) { return QString::fromLatin1(s); };
    QStringList a{t("-hide_banner"), t("-nostdin"), t("-loglevel"), t("error"), t("-y"),
                  t("-progress"), t("pipe:1")};
    a << MediaInfo::rangeArguments(source.start, source.end) << t("-i") << t("file:") + source.path;
    const bool cover = target.cover && source.info.hasCover;
    // 途中から読むと、頭にあるジャケットを読み飛ばす。もう一度、頭から開いて取る
    if (cover && source.part())
        a << t("-i") << t("file:") + source.path;
    a << t("-map") << t("0:a:0");
    if (cover) {
        a << t("-map") << (source.part() ? t("1:v:disp:attached_pic?") : t("0:v:disp:attached_pic?")) << t("-c:v") << t("copy") << t("-disposition:v")
          << t("attached_pic");
    }
    // Opus と Vorbis は曲名などを音の流れの側に持つので、両方から写す
    a << t("-map_metadata") << t("0") << t("-map_metadata:g") << t("0:s:a:0");
    if (source.part()) {
        // ファイルに入っているのはアルバム全体の情報。この曲のものに替える
        const auto tag = [&](const char *name, const QString &value) {
            for (const char *place : {"-metadata", "-metadata:s:a:0"})
                a << t(place) << t(name) + QLatin1Char('=') + value;
        };
        tag("title", source.info.title);
        tag("artist", source.info.artist);
        tag("album", source.info.album);
        tag("track", source.info.track);
        tag("cuesheet", {});
        tag("lyrics", {});
        a << t("-map_chapters") << t("-1");
    }
    if (settings.applyGain && std::abs(source.gain) >= 0.05)
        a << t("-af") << t("volume=") + number(source.gain) + t("dB");

    QString encoder = target.encoder;
    if (target.id == QLatin1String("wav") && settings.bits == 24)
        encoder = t("pcm_s24le");
    a << t("-c:a") << encoder;
    if (target.lossless) {
        if (settings.bits == 16 && target.id != QLatin1String("wav"))
            a << t("-sample_fmt") << (target.id == QLatin1String("alac") ? t("s16p") : t("s16"));
    } else {
        const int rate = settings.bitrate > 0 ? settings.bitrate : target.defaultBitrate;
        a << t("-b:a") << QString::number(rate) + t("k");
    }
    // Opus は 48000 Hz で持つ決まりなので、指定しても渡さない
    if (settings.sampleRate > 0 && target.id != QLatin1String("opus"))
        a << t("-ar") << QString::number(settings.sampleRate);
    a << t("-f") << target.container << t("file:") + output;
    return a;
}

} // namespace

QString fileName(const Source &source, int number, int count, const QString &nameTemplate)
{
    const QString original = QFileInfo(source.path).completeBaseName();
    const int width = std::max<int>(2, int(QString::number(count).size()));
    const QList<std::pair<QString, QString>> words{
        {QStringLiteral("{番号}"), QString::number(number).rightJustified(width, QLatin1Char('0'))},
        {QStringLiteral("{曲名}"), source.info.title.isEmpty() ? original : source.info.title},
        {QStringLiteral("{歌手}"), source.info.artist},
        {QStringLiteral("{アルバム}"), source.info.album},
        {QStringLiteral("{元の名前}"), original},
    };
    // 曲名の中の「{番号}」を読み替えないよう、前から 1 度だけ置き換える
    QString result;
    for (qsizetype i = 0; i < nameTemplate.size();) {
        bool replaced = false;
        for (const auto &[word, value] : words) {
            if (QStringView(nameTemplate).mid(i).startsWith(word)) {
                result += value;
                i += word.size();
                replaced = true;
                break;
            }
        }
        if (!replaced)
            result += nameTemplate.at(i++);
    }
    result = clean(result);
    return result.isEmpty() ? clean(original) : result;
}

Plan make(const QList<Source> &sources, const Settings &settings)
{
    Plan plan;
    const Format &target = format(settings.format);
    const QDir directory(settings.directory);

    // 元のファイルは、どの設定でも上書きしない
    QSet<QString> originals;
    for (const Source &source : sources)
        originals << QFileInfo(source.path).canonicalFilePath();

    QSet<QString> used;
    for (qsizetype i = 0; i < sources.size(); ++i) {
        const Source &source = sources.at(i);
        if (!source.info.hasAudio || (source.info.hasVideo && !settings.takeAudioFromVideo)) {
            ++plan.skipped;
            continue;
        }

        const QString base = fileName(source, int(i) + 1, int(sources.size()), settings.nameTemplate);
        const auto path = [&](int copy) {
            const QString suffix = copy > 1 ? QStringLiteral(" (%1)").arg(copy) : QString();
            return directory.absoluteFilePath(base + suffix + QLatin1Char('.') + target.suffix);
        };
        QString output = path(1);
        const bool exists = QFileInfo::exists(output);
        if (exists)
            ++plan.existing;
        if (exists && settings.existing == Existing::Skip) {
            ++plan.skipped;
            continue;
        }
        const auto taken = [&](const QString &candidate) {
            if (used.contains(candidate))
                return true;
            const QFileInfo info(candidate);
            if (!info.exists())
                return false;
            return settings.existing != Existing::Overwrite || originals.contains(info.canonicalFilePath());
        };
        for (int copy = 2; taken(output); ++copy)
            output = path(copy);
        used << output;

        Job job;
        job.source = source.path;
        job.output = output;
        const QFileInfo info(output);
        job.partial = info.dir().absoluteFilePath(QLatin1Char('.') + info.fileName() + QStringLiteral(".part"));
        job.duration = source.info.duration;
        job.row = int(i);

        const bool louder = settings.applyGain && std::abs(source.gain) >= 0.05;
        const bool copy = settings.copyUnchanged && !source.part() && !louder && !source.info.hasVideo && settings.sampleRate == 0
            && settings.bits == 0 && settings.bitrate == 0 && sameCodec(source.info.codec, target)
            && QFileInfo(source.path).suffix().compare(target.suffix, Qt::CaseInsensitive) == 0;
        if (!copy) {
            job.arguments = arguments(source, target, settings, job.partial);
            if (!target.lossless && !losslessCodec(source.info.codec))
                ++plan.lossyAgain;
        }
        plan.jobs << job;
    }
    return plan;
}

} // namespace EncodePlan
