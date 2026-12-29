#include "Midi.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <map>

namespace {

struct Reader {
    const QByteArray &data;
    qsizetype at = 0;
    bool bad = false;
    bool has(qsizetype count) const { return !bad && at + count <= data.size(); }
    quint32 big(int size)
    {
        if (!has(size)) {
            bad = true;
            return 0;
        }
        quint32 value = 0;
        for (int i = 0; i < size; ++i)
            value = value << 8 | uchar(data[at++]);
        return value;
    }
    uchar byte() { return uchar(big(1)); }
    quint32 vlq() // 7 ビットずつ、続く間は上の 1 ビットが立つ
    {
        quint32 value = 0;
        for (int i = 0; i < 4; ++i) {
            const uchar b = byte();
            value = value << 7 | (b & 0x7f);
            if (!(b & 0x80))
                return value;
        }
        bad = true;
        return 0;
    }
    QByteArray take(qsizetype count)
    {
        if (!has(count)) {
            bad = true;
            return {};
        }
        const QByteArray part = data.mid(at, count);
        at += count;
        return part;
    }
};

// RIFF で包んだもの（.rmi）は、中の data を出す
QByteArray unwrap(const QByteArray &data)
{
    if (!data.startsWith("RIFF") || data.mid(8, 4) != "RMID")
        return data;
    for (qsizetype at = 12; at + 8 <= data.size();) {
        const quint32 size = quint32(uchar(data[at + 4])) | quint32(uchar(data[at + 5])) << 8 | quint32(uchar(data[at + 6])) << 16
            | quint32(uchar(data[at + 7])) << 24;
        if (data.mid(at, 4) == "data")
            return data.mid(at + 8, size);
        at += 8 + qsizetype(size) + (size & 1);
    }
    return {};
}

struct Word {
    quint64 tick;
    int order; // 同じ時刻なら、ファイルの中の順
    QByteArray text;
};

// 歌詞の印を行に組む。「/」「\」で始まるもの、改行で終わるものは、そこで行が替わる
Lyrics build(const QList<std::pair<qint64, QString>> &words)
{
    Lyrics lyrics;
    bool fresh = true;
    for (auto [time, text] : words) {
        bool before = false, after = false;
        while (!text.isEmpty() && (text.front() == QLatin1Char('/') || text.front() == QLatin1Char('\\'))) {
            before = true;
            text.remove(0, 1);
        }
        while (!text.isEmpty() && (text.back() == QLatin1Char('\r') || text.back() == QLatin1Char('\n'))) {
            after = true;
            text.chop(1);
        }
        text.remove(QLatin1Char('\r'));
        text.replace(QLatin1Char('\n'), QLatin1Char(' '));
        if (before)
            fresh = true;
        if (!text.isEmpty()) {
            if (fresh || lyrics.lines.isEmpty()) {
                lyrics.lines.append({time, -1, {}});
                fresh = false;
            }
            lyrics.lines.last().parts.append({time, text});
        }
        if (after)
            fresh = true;
    }
    return lyrics;
}

QMutex &lock()
{
    static QMutex mutex;
    return mutex;
}
QString &currentFont()
{
    static QString font;
    return font;
}
QHash<QString, QString> &originals()
{
    static QHash<QString, QString> map;
    return map;
}

} // namespace

namespace Midi {

bool isMidi(const QString &path)
{
    static const QSet<QString> suffixes{QStringLiteral("mid"), QStringLiteral("midi"), QStringLiteral("kar"), QStringLiteral("rmi")};
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

std::optional<Song> read(const QByteArray &raw)
{
    const QByteArray data = unwrap(raw);
    Reader r{data};
    if (!data.startsWith("MThd"))
        return std::nullopt;
    r.at = 4;
    const quint32 headLength = r.big(4);
    r.big(2); // 形式
    const quint32 tracks = r.big(2);
    const quint32 division = r.big(2);
    if (r.bad || headLength < 6 || division == 0)
        return std::nullopt;
    r.at = 8 + qsizetype(headLength);

    std::map<quint64, quint32> tempos{{0, 500000}}; // 刻み → 1 拍のマイクロ秒
    quint64 last = 0;
    QString title;
    QList<Word> lyricWords;
    QList<QList<Word>> textWords;
    int order = 0;
    for (quint32 t = 0; t < tracks; ++t) {
        if (!r.has(8))
            return std::nullopt;
        const QByteArray id = r.take(4);
        const quint32 length = r.big(4);
        if (id != "MTrk") {
            r.take(length); // 知らない区切りは飛ばす
            continue;
        }
        if (!r.has(length))
            return std::nullopt;
        const qsizetype end = r.at + qsizetype(length);
        quint64 tick = 0;
        uchar running = 0;
        textWords.append(QList<Word>());
        while (r.at < end && !r.bad) {
            tick += r.vlq();
            uchar status = r.byte();
            if (status == 0xff) {
                const uchar type = r.byte();
                const QByteArray body = r.take(r.vlq());
                if (type == 0x2f)
                    break;
                if (type == 0x51 && body.size() == 3)
                    tempos[tick] = quint32(uchar(body[0])) << 16 | quint32(uchar(body[1])) << 8 | uchar(body[2]);
                else if (type == 0x03 && title.isEmpty())
                    title = Lyrics::decode(body, Lyrics::guessEncoding(body)).trimmed();
                else if (type == 0x05)
                    lyricWords.append({tick, order++, body});
                else if (type == 0x01)
                    textWords.last().append({tick, order++, body});
            } else if (status == 0xf0 || status == 0xf7) {
                r.take(r.vlq());
            } else {
                if (status < 0x80) { // 前と同じ種類の印。この字はもう中身
                    if (!running)
                        return std::nullopt;
                    --r.at;
                    status = running;
                } else {
                    running = status;
                }
                r.take((status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0 ? 1 : 2);
            }
            last = std::max(last, tick);
        }
        if (r.bad)
            return std::nullopt;
        r.at = end;
    }

    // 刻みを秒へ。SMPTE の書き方は、1 秒の刻みが決まっている
    const auto seconds = [&](quint64 tick) {
        if (division & 0x8000) {
            const int fps = -int(qint8(division >> 8));
            return double(tick) / (fps * int(division & 0xff));
        }
        double time = 0;
        quint64 from = 0;
        quint32 tempo = 500000;
        for (const auto &[at, value] : tempos) {
            if (at >= tick)
                break;
            time += double(at - from) * tempo / 1e6 / division;
            from = at;
            tempo = value;
        }
        return time + double(tick - from) * tempo / 1e6 / division;
    };

    Song song;
    song.seconds = seconds(last);
    song.title = title;
    // 歌詞の印が無ければ、.kar の書き方（文字の印に、@ の見出しと / \ の改行）
    QList<Word> words = lyricWords;
    if (words.isEmpty()) {
        for (const QList<Word> &list : std::as_const(textWords)) {
            const bool karaoke = std::any_of(list.cbegin(), list.cend(), [](const Word &w) {
                return w.text.startsWith('@') || w.text.startsWith('/') || w.text.startsWith('\\');
            });
            if (karaoke && list.size() > words.size())
                words = list;
        }
    }
    std::stable_sort(words.begin(), words.end(), [](const Word &a, const Word &b) { return a.tick < b.tick; });
    // 文字コードは、全部まとめて見分けてから、1 つずつ読む（1 つだけでは見分けにくい）
    QByteArray all;
    for (const Word &w : std::as_const(words))
        all += w.text;
    const QByteArray encoding = Lyrics::guessEncoding(all);
    QList<std::pair<qint64, QString>> pieces;
    for (const Word &w : std::as_const(words)) {
        if (!w.text.startsWith('@'))
            pieces.append({qint64(seconds(w.tick) * 1000 + 0.5), Lyrics::decode(w.text, encoding)});
    }
    song.lyrics = build(pieces);
    return song;
}

QByteArray probe(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 32 * 1024 * 1024)
        return {};
    const auto song = read(file.readAll());
    if (!song)
        return {};
    QJsonObject tags;
    if (!song->title.isEmpty())
        tags.insert(QStringLiteral("title"), song->title);
    if (!song->lyrics.lines.isEmpty())
        tags.insert(QStringLiteral("lyrics"), song->lyrics.toLrc(true));
    const QJsonObject format{{QStringLiteral("format_name"), QStringLiteral("midi")},
                             {QStringLiteral("duration"), QString::number(song->seconds + kTail, 'f', 3)},
                             {QStringLiteral("tags"), tags}};
    const QJsonObject stream{{QStringLiteral("index"), 0},
                             {QStringLiteral("codec_type"), QStringLiteral("audio")},
                             {QStringLiteral("codec_name"), QStringLiteral("midi")},
                             {QStringLiteral("sample_rate"), QStringLiteral("44100")},
                             {QStringLiteral("channels"), 2}};
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), format}, {QStringLiteral("streams"), QJsonArray{stream}}})
        .toJson(QJsonDocument::Compact);
}

int argument(const QStringList &arguments)
{
    for (int i = 0; i < arguments.size(); ++i) {
        QString path = arguments[i];
        if (path.startsWith(QLatin1String("file:")))
            path.remove(0, 5);
        if (isMidi(path))
            return i;
    }
    return -1;
}

QStringList swap(QStringList arguments, int index, const QString &file)
{
    arguments[index] = arguments[index].startsWith(QLatin1String("file:")) ? QStringLiteral("file:") + file : file;
    return arguments;
}

QStringList fontDirs()
{
    QStringList dirs;
    for (const QString &base : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        for (const char *name : {"/soundfonts", "/sounds/sf2", "/sounds/sf3"})
            dirs << base + QLatin1String(name);
    }
    dirs << QStringLiteral("/usr/share/soundfonts") << QStringLiteral("/usr/share/sounds/sf2");
    dirs.removeDuplicates();
    return dirs;
}

QStringList fontFiles(const QStringList &dirs)
{
    QStringList found;
    QSet<QString> seen;
    for (const QString &dir : dirs) {
        const QFileInfoList files = QDir(dir).entryInfoList({QStringLiteral("*.sf2"), QStringLiteral("*.sf3"), QStringLiteral("*.SF2"), QStringLiteral("*.SF3")},
                                                            QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &file : files) {
            const QString real = file.canonicalFilePath();
            if (real.isEmpty() || seen.contains(real))
                continue;
            seen.insert(real);
            found << file.absoluteFilePath();
        }
    }
    return found;
}

QString pickFont(const QString &chosen, const QStringList &found)
{
    if (chosen != QLatin1String("auto") && !chosen.isEmpty() && (found.contains(chosen) || QFileInfo(chosen).isFile()))
        return chosen;
    for (const char *name : {"default", "fluidr3", "generaluser"}) {
        for (const QString &file : found) {
            if (QFileInfo(file).fileName().toLower().contains(QLatin1String(name)))
                return file;
        }
    }
    return found.value(0);
}

void setFont(const QString &file)
{
    QMutexLocker locked(&lock());
    currentFont() = file;
}

QString font()
{
    QMutexLocker locked(&lock());
    return currentFont();
}

QString cacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/midi");
}

QString renderedFor(const QString &path, const QString &font)
{
    if (font.isEmpty())
        return {};
    const QFileInfo song(path), sound(font);
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(song.absoluteFilePath().toUtf8());
    hash.addData(QByteArray::number(song.size()) + ':' + QByteArray::number(song.lastModified().toMSecsSinceEpoch()));
    hash.addData(sound.absoluteFilePath().toUtf8());
    hash.addData(QByteArray::number(sound.size()) + ':' + QByteArray::number(sound.lastModified().toMSecsSinceEpoch()));
    const QString file = cacheDir() + QLatin1Char('/') + QString::fromLatin1(hash.result().toHex().left(24)) + QStringLiteral(".flac");
    QMutexLocker locked(&lock());
    originals().insert(file, song.absoluteFilePath());
    return file;
}

QString rendered(const QString &path)
{
    return renderedFor(path, font());
}

QString source(const QString &path)
{
    if (!isMidi(path))
        return path;
    const QString file = rendered(path);
    return !file.isEmpty() && QFileInfo::exists(file) ? file : path;
}

QString original(const QString &file)
{
    QMutexLocker locked(&lock());
    return originals().value(file, file);
}

QStringList renderArguments(const QString &font, const QString &midi, const QString &wav)
{
    return {QStringLiteral("-n"), QStringLiteral("-i"), QStringLiteral("-q"), QStringLiteral("-F"), wav,
            QStringLiteral("-T"), QStringLiteral("wav"), QStringLiteral("-O"), QStringLiteral("float"),
            QStringLiteral("-r"), QStringLiteral("44100"), QStringLiteral("-g"), QStringLiteral("0.6"), font, midi};
}

} // namespace Midi
