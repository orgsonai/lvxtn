#include "MediaKind.h"

#include "Remote.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <sys/stat.h>

namespace Media {

namespace {

QSet<QString> set(const char *words)
{
    const QStringList list = QString::fromLatin1(words).split(QLatin1Char(' '));
    return QSet<QString>(list.cbegin(), list.cend());
}

} // namespace

MediaKind kindOfName(const QString &fileName)
{
    if (Remote::isAddress(fileName)) {
        const MediaKind kind = kindOfName(Remote::name(fileName));
        // http では、名前から分からないものも、配信の一覧も、再生の部品に読ませてみる
        return Remote::direct(fileName) && (kind == MediaKind::Other || kind == MediaKind::Playlist) ? MediaKind::Video : kind;
    }
    static const QSet<QString> images = set(
        "jpg jpeg jpe jfif png apng gif webp avif avifs heic heif jxl jp2 j2k tif tiff bmp svg svgz ico tga dds exr "
        "hdr psd xcf qoi pcx ppm pgm pbm pnm cr2 cr3 nef arw dng orf rw2 raf pef srw");
    static const QSet<QString> audio = set(
        "mp3 aac m4a m4b opus ogg oga flac alac wav aif aiff aifc ape wv tta tak wma dsf dff ac3 eac3 dts thd mka "
        "mpc shn au amr spx mod xm s3m it mid midi kar rmi");
    static const QSet<QString> video = set(
        "mp4 m4v mkv webm avi mov qt wmv asf flv f4v mpg mpeg mpe m2v m2ts mts ts vob ogv ogm 3gp 3g2 rm rmvb divx "
        "mxf y4m nut dv");
    static const QSet<QString> playlists = set("m3u8 m3u cue");
    static const QSet<QString> discs = set("iso");
    static const QSet<QString> books = set("zip cbz"); // フォルダのように開く

    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (images.contains(suffix))
        return MediaKind::Image;
    if (audio.contains(suffix))
        return MediaKind::Audio;
    if (video.contains(suffix))
        return MediaKind::Video;
    if (playlists.contains(suffix))
        return MediaKind::Playlist;
    if (discs.contains(suffix))
        return MediaKind::Disc;
    if (books.contains(suffix))
        return MediaKind::Book;
    return MediaKind::Other;
}

MediaKind kindOfPath(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir())
        return isDvdFolder(path) ? MediaKind::Disc : MediaKind::Folder;
    if (isBlockDevice(path))
        return MediaKind::Disc;
    return kindOfName(path);
}

QString kindName(MediaKind kind)
{
    switch (kind) {
    case MediaKind::Folder:
        return QStringLiteral("folder");
    case MediaKind::Book:
        return QStringLiteral("book");
    case MediaKind::Image:
        return QStringLiteral("image");
    case MediaKind::Video:
        return QStringLiteral("video");
    case MediaKind::Audio:
        return QStringLiteral("audio");
    case MediaKind::Playlist:
        return QStringLiteral("playlist");
    case MediaKind::Disc:
        return QStringLiteral("disc");
    case MediaKind::Other:
        break;
    }
    return QStringLiteral("other");
}

bool isSubtitle(const QString &fileName)
{
    static const QStringList suffixes{QStringLiteral("srt"), QStringLiteral("ass"), QStringLiteral("ssa"),
                                      QStringLiteral("vtt"), QStringLiteral("sub"), QStringLiteral("idx"),
                                      QStringLiteral("sup"), QStringLiteral("smi"), QStringLiteral("lrc")};
    return suffixes.contains(fileName.section(QLatin1Char('/'), -1).section(QLatin1Char('.'), 1).section(QLatin1Char('.'), -1),
                             Qt::CaseInsensitive);
}

bool isBlockDevice(const QString &path)
{
    struct stat info;
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 && S_ISBLK(info.st_mode);
}

bool isDvdFolder(const QString &path)
{
    // 名前の絞り込みは大文字と小文字を区別しない。写した DVD は小文字のこともある
    return !QDir(path)
                .entryList({QStringLiteral("VIDEO_TS"), QStringLiteral("VIDEO_TS.IFO")}, QDir::Dirs | QDir::Files)
                .isEmpty();
}

bool naturalLess(const QString &a, const QString &b)
{
    static const QCollator collator = [] {
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        return c;
    }();
    const int order = collator.compare(a, b);
    return order != 0 ? order < 0 : a < b;
}

QStringList collectAudio(const QStringList &paths, bool videos)
{
    QStringList result;
    for (const QString &path : paths) {
        if (Remote::isAddress(path)) {
            result << path;
            continue;
        }
        const QFileInfo info(path);
        if (!info.isDir()) {
            result << info.absoluteFilePath();
            continue;
        }
        QStringList inside;
        QDirIterator it(info.absoluteFilePath(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            const MediaKind kind = kindOfName(file);
            if (kind == MediaKind::Audio || (videos && kind == MediaKind::Video))
                inside << file;
        }
        std::sort(inside.begin(), inside.end(), naturalLess);
        result << inside;
    }
    return result;
}

} // namespace Media
