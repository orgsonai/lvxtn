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
        {t("opus"), t("Opus"), t("opus"), t("libopus"), t("opus"), false, false, {32, 48, 64, 96, 128, 160, 192, 256}, 160},
        {t("mp3"), t("MP3"), t("mp3"), t("libmp3lame"), t("mp3"), false, true, {48, 64, 96, 128, 192, 256, 320}, 256},
        {t("aac"), t("AAC"), t("m4a"), t("aac"), t("ipod"), false, true, {48, 64, 96, 128, 192, 256, 320}, 256},
        {t("vorbis"), t("Vorbis"), t("ogg"), t("libvorbis"), t("ogg"), false, false, {64, 96, 128, 192, 256, 320}, 192},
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

const QList<Container> &containers()
{
    const auto t = [](const char *s) { return QString::fromLatin1(s); };
    static const QList<Container> list{
        {t("mp4"), t("MP4"), t("mp4"), {t("h264"), t("hevc"), t("av1")}},
        {t("mkv"), t("MKV"), t("matroska"), {t("h264"), t("hevc"), t("av1"), t("vp9")}},
        {t("webm"), t("WebM"), t("webm"), {t("vp9"), t("av1")}},
    };
    return list;
}

const Container &container(const QString &id)
{
    for (const Container &c : containers()) {
        if (c.id == id)
            return c;
    }
    return containers().first();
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
    if (source.graph.isEmpty())
        a << t("-map") << t("0:a:0");
    else
        a << t("-filter_complex") << source.graph << t("-map") << t("[out]");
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
    if (source.dropLyrics) {
        for (const char *name : {"lyrics", "LYRICS", "lyrics-eng", "lyrics-jpn", "lyrics-xxx", "UNSYNCEDLYRICS", "SYNCEDLYRICS"}) {
            for (const char *place : {"-metadata", "-metadata:s:a:0"})
                a << t(place) << t(name) + QLatin1Char('=');
        }
        a << t("-map_chapters") << t("-1");
    }
    if (const QString level = levelFilter(source, settings); source.graph.isEmpty() && !level.isEmpty())
        a << t("-af") << level;

    a << encodeArguments(source.info, settings);
    a << t("-f") << target.container << t("file:") + output;
    return a;
}

// この入れ物に入れる時の字幕の形式。入れられなければ空
QString subtitleFor(const QString &codec, const QString &box)
{
    static const QSet<QString> texts{QStringLiteral("subrip"), QStringLiteral("ass"), QStringLiteral("ssa"),
                                     QStringLiteral("webvtt"), QStringLiteral("mov_text"), QStringLiteral("text")};
    static const QSet<QString> pictures{QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("dvd_subtitle"),
                                        QStringLiteral("dvb_subtitle")};
    if (box == QLatin1String("mkv")) {
        if (codec == QLatin1String("mov_text") || codec == QLatin1String("text"))
            return QStringLiteral("srt");
        return texts.contains(codec) || pictures.contains(codec) ? QStringLiteral("copy") : QString();
    }
    if (!texts.contains(codec))
        return {};
    return box == QLatin1String("webm") ? QStringLiteral("webvtt") : QStringLiteral("mov_text");
}

QStringList movieArguments(const Source &source, const Container &box, const QString &codec, const Settings &settings,
                           const QString &output)
{
    const auto t = [](const char *s) { return QString::fromLatin1(s); };
    const bool mkv = box.id == QLatin1String("mkv");
    QStringList a{t("-hide_banner"), t("-nostdin"), t("-loglevel"), t("error"), t("-y"), t("-progress"), t("pipe:1"),
                  t("-i"), t("file:") + source.path,
                  // 大文字の V は、ジャケットを除いた映像
                  t("-map"), t("0:V:0"), t("-map"), t("0:a?")};
    int kept = 0;
    for (qsizetype i = 0; i < source.info.subtitles.size(); ++i) {
        const QString as = subtitleFor(source.info.subtitles.at(i), box.id);
        if (as.isEmpty())
            continue;
        a << t("-map") << QStringLiteral("0:s:%1").arg(i) << QStringLiteral("-c:s:%1").arg(kept++) << as;
    }
    if (mkv)
        a << t("-map") << t("0:t?") << t("-c:t") << t("copy"); // 字幕の書体
    a << t("-map_metadata") << t("0") << t("-map_chapters") << t("0");

    // 縦の動画でも同じように、短い辺で決める。2 で割り切れない大きさは作れない形式が多い
    const int most = settings.movieHeight > 0 ? settings.movieHeight : 100000;
    QString picture = QStringLiteral("scale=w='if(gte(iw,ih),-2,trunc(min(%1,iw)/2)*2)':"
                                    "h='if(gte(iw,ih),trunc(min(%1,ih)/2)*2,-2)'").arg(most);
    // 色の決まりが書かれていない動画は、再生する側が大きさから決める。小さくした後も、元と同じ色で見えるように書き添える
    if (const QString color = source.info.assumedColor; !color.isEmpty() && source.info.hdr.isEmpty())
        picture += QStringLiteral(":in_color_matrix=%1:out_color_matrix=%1,setparams=colorspace=%1").arg(color);
    if (!settings.movieShader.isEmpty()) {
        // 短い辺が決めた大きさ（決めていなければ 4K）になるまで、最大 2 倍。4K より大きいものは縮めない
        const QString scale = settings.movieHeight > 0 ? QStringLiteral("min(2,%1/min(iw,ih))").arg(settings.movieHeight)
                                                       : QStringLiteral("min(2,max(1,2160/min(iw,ih)))");
        // range を決めないと、明るさの幅が画像と同じ「全域」になり、機械によっては黒がつぶれる
        picture = QStringLiteral("libplacebo=w='2*round(iw*%1/2)':h='2*round(ih*%1/2)':range=limited:custom_shader_path=%2")
                      .arg(scale, filterPath(settings.movieShader));
    }
    // H.264 では HDR を扱えない機械がほとんど。そのままだと白っぽくなるので、普通の明るさに直す。
    // ほかの形式は HDR のまま残す
    if (codec == QLatin1String("h264") && !source.info.hdr.isEmpty())
        picture += QStringLiteral(",zscale=tin=%1:min=bt2020nc:pin=bt2020:t=linear:npl=100,format=gbrpf32le,"
                                  "zscale=p=bt709,tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv")
                       .arg(source.info.hdr);
    a << t("-vf") << picture;
    const int q = std::clamp(settings.movieQuality, 0, 2);
    const auto pick = [q](int fine, int normal, int small) { return QString::number(q == 0 ? fine : q == 1 ? normal : small); };
    const bool gpu = settings.movieGpu && codec != QLatin1String("vp9");
    if (gpu) {
        a << t("-c:v") << codec + t("_nvenc") << t("-preset") << t("p5") << t("-rc") << t("vbr") << t("-b:v") << t("0")
          << t("-cq") << (codec == QLatin1String("av1") ? pick(26, 32, 39) : pick(20, 25, 31));
    } else if (codec == QLatin1String("hevc")) {
        a << t("-c:v") << t("libx265") << t("-crf") << pick(20, 24, 29) << t("-x265-params") << t("log-level=error");
    } else if (codec == QLatin1String("av1")) {
        a << t("-c:v") << t("libsvtav1") << t("-preset") << t("6") << t("-crf") << pick(24, 31, 40);
    } else if (codec == QLatin1String("vp9")) {
        a << t("-c:v") << t("libvpx-vp9") << t("-b:v") << t("0") << t("-crf") << pick(24, 31, 39) << t("-row-mt")
          << t("1") << t("-cpu-used") << t("3");
    } else {
        a << t("-c:v") << t("libx264") << t("-crf") << pick(18, 21, 26);
    }
    if (codec == QLatin1String("h264"))
        a << t("-pix_fmt") << t("yuv420p"); // 10 bit の H.264 は、再生できない機械が多い
    if (codec == QLatin1String("hevc") && !mkv)
        a << t("-tag:v") << t("hvc1"); // Apple の機械でも開けるように

    const QString level = levelFilter(source, settings);
    const bool louder = !level.isEmpty();
    QStringList filters;
    if (louder)
        filters << level;
    if (box.id == QLatin1String("webm")) {
        filters << t("aformat=channel_layouts=7.1|5.1|stereo|mono"); // Opus が受け取れる並び
        a << t("-c:a") << t("libopus");
    } else if (mkv && !louder) {
        a << t("-c:a") << t("copy");
    } else {
        a << t("-c:a") << t("aac") << t("-b:a") << t("256k");
    }
    if (!filters.isEmpty())
        a << t("-af") << filters.join(QLatin1Char(','));
    if (box.id == QLatin1String("mp4"))
        a << t("-movflags") << t("+faststart");
    a << t("-f") << box.muxer << t("file:") + output;
    return a;
}

} // namespace

QString filterPath(const QString &path)
{
    // 部品の中の値として 1 回、部品の並びとしてもう 1 回、読み解かれる
    QString value;
    for (const QChar c : path) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('\'') || c == QLatin1Char(':'))
            value += QLatin1Char('\\');
        value += c;
    }
    QString result;
    for (const QChar c : std::as_const(value)) {
        if (QStringLiteral("\\'[],;").contains(c))
            result += QLatin1Char('\\');
        result += c;
    }
    return result;
}

QString levelFilter(const Source &source, const Settings &settings)
{
    switch (settings.level) {
    case Level::Keep:
        break;
    case Level::List:
        return Loudness::filter(source.gain, false); // 割れないように、もう全曲を下げてある
    case Level::Target: {
        if (!source.loudness || !(source.loudness->lufs > -70)) // 無音か、測れなかった
            break;
        const double gain = std::clamp(settings.levelAt - source.loudness->lufs, -40.0, 20.0);
        return Loudness::filter(gain, source.loudness->truePeak + gain > Loudness::Options().ceiling);
    }
    case Level::Shift:
        return Loudness::filter(settings.levelBy, true);
    }
    return {};
}

int bitrateFor(const MediaInfo &info, const Format &format)
{
    if (format.lossless)
        return 0;
    if (info.bitrate <= 0 || info.bits > 0 || losslessCodec(info.codec) || info.hasVideo) // 動画は、音だけの量が分からないことがある
        return format.defaultBitrate;
    int rate = info.bitrate;
    if (format.id == QLatin1String("mp3")) {
        // MP3 で選べる値のうち、元を下回らない一番小さいもの。わずかな端数は切り捨てる
        for (const int step : {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}) {
            if (step == 320 || step >= rate * 0.98) {
                rate = step;
                break;
            }
        }
    }
    if (format.id != info.codec)
        rate = std::min(rate, format.defaultBitrate);
    return std::clamp(rate, format.id == QLatin1String("vorbis") ? 64 : 32, 320);
}

QStringList encodeArguments(const MediaInfo &info, const Settings &settings)
{
    const auto t = [](const char *s) { return QString::fromLatin1(s); };
    const Format &target = format(settings.format);
    QStringList a;
    QString encoder = target.encoder;
    // 音量を変えると細かい数になるが、元より細かくは残さない
    const int bits = settings.bits > 0 ? settings.bits : info.bits > 16 ? 24 : 16;
    if (target.id == QLatin1String("wav") && bits == 24)
        encoder = t("pcm_s24le");
    a << t("-c:a") << encoder;
    if (target.lossless) {
        if (bits == 16 && target.id != QLatin1String("wav"))
            a << t("-sample_fmt") << (target.id == QLatin1String("alac") ? t("s16p") : t("s16"));
    } else {
        const int rate = settings.bitrate > 0 ? settings.bitrate : bitrateFor(info, target);
        a << t("-b:a") << QString::number(rate) + t("k");
    }
    // Opus は 48000 Hz で持つ決まりなので、指定しても渡さない
    if (settings.sampleRate > 0 && target.id != QLatin1String("opus"))
        a << t("-ar") << QString::number(settings.sampleRate);
    return a;
}

QStringList songArguments(const Source &source, const Settings &settings, const QString &output)
{
    return arguments(source, format(settings.format), settings, output);
}

QString fileName(const Source &source, int number, int count, const QString &nameTemplate)
{
    const QString original = QFileInfo(source.path).completeBaseName();
    const int width = std::max<int>(2, int(QString::number(count).size()));
    const QList<std::pair<QString, QString>> words{
        {QStringLiteral("{番号}"), QString::number(number).rightJustified(width, QLatin1Char('0'))},
        {QStringLiteral("{number}"), QString::number(number).rightJustified(width, QLatin1Char('0'))},
        {QStringLiteral("{曲名}"), source.info.title.isEmpty() ? original : source.info.title},
        {QStringLiteral("{title}"), source.info.title.isEmpty() ? original : source.info.title},
        {QStringLiteral("{歌手}"), source.info.artist},
        {QStringLiteral("{artist}"), source.info.artist},
        {QStringLiteral("{アルバム}"), source.info.album},
        {QStringLiteral("{album}"), source.info.album},
        {QStringLiteral("{元の名前}"), original},
        {QStringLiteral("{name}"), original},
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
    const Container &box = container(settings.movieContainer);
    const QString codec = box.codecs.contains(settings.movieCodec) ? settings.movieCodec : box.codecs.first();

    // 元のファイルは、どの設定でも上書きしない
    QSet<QString> originals;
    for (const Source &source : sources)
        originals << QFileInfo(source.path).canonicalFilePath();

    QSet<QString> used;
    for (qsizetype i = 0; i < sources.size(); ++i) {
        const Source &source = sources.at(i);
        const bool movie = source.info.hasVideo && settings.movies == Movies::Convert;
        plan.movies += source.info.hasVideo;
        if (source.info.hasVideo ? settings.movies == Movies::Skip || (!movie && !source.info.hasAudio)
                                 : !source.info.hasAudio) {
            ++plan.skipped;
            continue;
        }

        const QString base = fileName(source, int(i) + 1, int(sources.size()), settings.nameTemplate);
        const auto path = [&](int copy) {
            const QString suffix = copy > 1 ? QStringLiteral(" (%1)").arg(copy) : QString();
            return directory.absoluteFilePath(base + suffix + QLatin1Char('.') + (movie ? box.id : target.suffix));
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

        if (movie) {
            job.movie = true;
            job.arguments = movieArguments(source, box, codec, settings, job.partial);
            for (const QString &subtitle : source.info.subtitles)
                plan.lostSubtitles += subtitleFor(subtitle, box.id).isEmpty();
            plan.jobs << job;
            continue;
        }

        const bool louder = !levelFilter(source, settings).isEmpty();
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
