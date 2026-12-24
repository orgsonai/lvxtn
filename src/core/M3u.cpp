#include "M3u.h"

#include <QDir>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace M3u {

QList<Entry> parse(const QString &text, const QString &directory, int *skipped)
{
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+://"));
    if (skipped)
        *skipped = 0;

    QList<Entry> entries;
    Entry next;
    const QDir base(directory);
    const QStringList rows = QString(text).remove(QChar(0xfeff)).split(QLatin1Char('\n'));
    for (QString row : rows) {
        if (row.endsWith(QLatin1Char('\r')))
            row.chop(1);
        if (row.trimmed().isEmpty())
            continue;
        if (row.startsWith(QLatin1String("#EXTINF:"))) {
            // #EXTINF:長さ 属性,曲名
            const QString info = row.mid(8);
            const qsizetype comma = info.indexOf(QLatin1Char(','));
            const QString length = info.left(comma).trimmed().section(QLatin1Char(' '), 0, 0);
            next.duration = std::max(0.0, length.toDouble());
            next.title = comma < 0 ? QString() : info.mid(comma + 1).trimmed();
            continue;
        }
        if (row.startsWith(QLatin1Char('#')))
            continue;

        if (row.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
            row = QUrl(row).toLocalFile();
        } else if (scheme.match(row).hasMatch()) {
            if (skipped)
                ++*skipped;
            next = {};
            continue;
        }
        next.path = QDir::cleanPath(base.absoluteFilePath(row));
        entries << next;
        next = {};
    }
    return entries;
}

QString write(const QList<Entry> &entries, const QString &directory)
{
    const QDir base(directory);
    QString text = QStringLiteral("#EXTM3U\n");
    for (const Entry &entry : entries) {
        if (entry.duration > 0 || !entry.title.isEmpty()) {
            QString title = entry.title;
            title.replace(QLatin1Char('\n'), QLatin1Char(' '));
            text += QStringLiteral("#EXTINF:%1,").arg(entry.duration > 0 ? qRound(entry.duration) : -1) + title
                + QLatin1Char('\n');
        }
        QString path = base.relativeFilePath(entry.path);
        if (path.startsWith(QLatin1String("../")))
            path = entry.path;
        else if (path.startsWith(QLatin1Char('#')))
            path.prepend(QLatin1String("./")); // 注釈の行と間違えられないように
        text += path + QLatin1Char('\n');
    }
    return text;
}

} // namespace M3u
