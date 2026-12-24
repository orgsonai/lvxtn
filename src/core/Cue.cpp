#include "Cue.h"

#include "MediaKind.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace {

// 「TITLE "夜 明け"」の後ろの部分
QString value(const QString &rest)
{
    const QString text = rest.trimmed();
    if (text.startsWith(QLatin1Char('"'))) {
        const qsizetype end = text.indexOf(QLatin1Char('"'), 1);
        return text.mid(1, end < 0 ? -1 : end - 1).trimmed();
    }
    return text;
}

QString locate(const QString &name, const QFileInfo &cue)
{
    const QDir dir = cue.dir();
    QString clean = name;
    clean.replace(QLatin1Char('\\'), QLatin1Char('/')); // Windows で作ったもの
    const QString written = QDir::cleanPath(dir.absoluteFilePath(clean));
    if (QFileInfo(written).isFile())
        return written;
    const QString base = QFileInfo(clean).fileName();
    const QStringList files = dir.entryList(QDir::Files, QDir::Name);
    for (const QString &wanted : {base, QFileInfo(base).completeBaseName(), cue.completeBaseName()}) {
        for (const QString &file : files) {
            if (Media::kindOfName(file) == MediaKind::Audio
                && (file.compare(wanted, Qt::CaseInsensitive) == 0
                    || QFileInfo(file).completeBaseName().compare(wanted, Qt::CaseInsensitive) == 0))
                return dir.absoluteFilePath(file);
        }
    }
    return written; // 無い。見つからない曲として出す
}

} // namespace

QList<M3u::Entry> Cue::parse(const QString &text, const QString &file)
{
    static const QRegularExpression index(QStringLiteral(R"(^0*1\s+(\d+):(\d+):(\d+))"));
    const QFileInfo cue(file);
    QList<M3u::Entry> entries;
    QString path;   // 今の FILE
    QString album;
    QString artist; // アルバム全体の歌手
    M3u::Entry now;
    bool inTrack = false;
    bool audio = false;
    bool placed = false;

    const auto finish = [&] {
        if (inTrack && audio && placed)
            entries << now;
        now = {};
        placed = false;
    };
    const QStringList rows = QString(text).remove(QChar(0xfeff)).split(QRegularExpression(QStringLiteral("[\r\n]+")));
    for (const QString &raw : rows) {
        const QString row = raw.trimmed();
        const QString word = row.section(QRegularExpression(QStringLiteral("\\s")), 0, 0).toUpper();
        const QString rest = row.mid(word.size()).trimmed();
        if (word == QLatin1String("FILE")) {
            // 後ろの「WAVE」などは要らない。引用符が無い書き方もある
            path = locate(rest.startsWith(QLatin1Char('"')) ? value(rest) : rest.section(QLatin1Char(' '), 0, -2), cue);
        } else if (word == QLatin1String("TRACK")) {
            finish();
            inTrack = true;
            audio = rest.endsWith(QLatin1String("AUDIO"), Qt::CaseInsensitive);
            now.track = rest.section(QLatin1Char(' '), 0, 0).toInt();
            now.artist = artist;
            now.album = album;
        } else if (word == QLatin1String("TITLE")) {
            (inTrack ? now.title : album) = value(rest);
        } else if (word == QLatin1String("PERFORMER")) {
            (inTrack ? now.artist : artist) = value(rest);
        } else if (word == QLatin1String("INDEX") && inTrack && !path.isEmpty()) {
            const auto m = index.match(rest);
            if (!m.hasMatch())
                continue; // INDEX 00 は曲の前の間。前の曲の終わりに入れる
            // 75 分の 1 秒まで書いてある
            now.start = m.captured(1).toInt() * 60 + m.captured(2).toInt() + m.captured(3).toInt() / 75.0;
            now.path = path;
            placed = true;
            if (audio && !entries.isEmpty() && entries.last().path == path && now.start > entries.last().start) {
                entries.last().end = now.start;
                entries.last().duration = entries.last().end - entries.last().start;
            }
        }
    }
    finish();
    return entries;
}
