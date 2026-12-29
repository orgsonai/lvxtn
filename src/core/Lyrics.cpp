#include "Lyrics.h"

#include <QStringDecoder>

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace {

// 12:34.56 / 12:34:56 / 12:34 / 12:34.567
const QString kTime = QStringLiteral(R"((\d{1,3}):(\d{1,2})(?:[.:](\d{1,3}))?)");

qint64 toMs(const QRegularExpressionMatch &match)
{
    // 小数は桁数で重みが違う。5 → 500、56 → 560、567 → 567
    const QString fraction = match.captured(3).leftJustified(3, QLatin1Char('0'));
    return (match.captured(1).toLongLong() * 60 + match.captured(2).toLongLong()) * 1000 + fraction.toLongLong();
}

QString stamp(qint64 ms)
{
    const qint64 hundredths = (std::max<qint64>(0, ms) + 5) / 10;
    return QStringLiteral("%1:%2.%3")
        .arg(hundredths / 6000, 2, 10, QLatin1Char('0'))
        .arg(hundredths / 100 % 60, 2, 10, QLatin1Char('0'))
        .arg(hundredths % 100, 2, 10, QLatin1Char('0'));
}

} // namespace

QString Lyrics::Line::text() const
{
    QString result;
    for (const Part &part : parts)
        result += part.text;
    return result;
}

Lyrics Lyrics::parse(const QString &source)
{
    static const QRegularExpression lineTag(QStringLiteral(R"(\G\s*\[)") + kTime + QStringLiteral(R"(\])"));
    static const QRegularExpression partTag(QStringLiteral("<") + kTime + QStringLiteral(">"));
    static const QRegularExpression infoTag(QStringLiteral(R"(^\s*\[([A-Za-z#]+):(.*)\]\s*$)"));

    Lyrics lyrics;
    qint64 offset = 0;
    QString text = source;
    text.remove(QChar(0xfeff));
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));

    const QStringList rows = text.split(QLatin1Char('\n'));
    for (const QString &row : rows) {
        const auto info = infoTag.match(row);
        if (info.hasMatch()) {
            if (info.captured(1).compare(QLatin1String("offset"), Qt::CaseInsensitive) == 0)
                offset = info.captured(2).trimmed().toLongLong();
            continue;
        }

        QList<qint64> starts; // 同じ歌詞を繰り返す行は、時刻が並んで付く
        qsizetype position = 0;
        for (auto tag = lineTag.match(row); tag.hasMatch(); tag = lineTag.match(row, position)) {
            starts << toMs(tag);
            position = tag.capturedEnd();
        }

        Line line;
        qint64 partStart = -1;
        bool hasPartTimes = false;
        const QString body = row.mid(position);
        qsizetype from = 0;
        for (auto it = partTag.globalMatch(body); it.hasNext();) {
            const auto tag = it.next();
            const QString before = body.mid(from, tag.capturedStart() - from);
            if (!before.isEmpty() && (hasPartTimes || !before.trimmed().isEmpty()))
                line.parts << Part{partStart, before};
            partStart = toMs(tag);
            hasPartTimes = true;
            from = tag.capturedEnd();
        }
        const QString rest = body.mid(from);
        if (rest.trimmed().isEmpty() && hasPartTimes)
            line.end = partStart; // 後ろに文字の無い印は、行の終わり
        else if (!rest.isEmpty())
            line.parts << Part{partStart, rest};

        if (!hasPartTimes && line.parts.size() == 1)
            line.parts[0].text = line.parts[0].text.trimmed();
        if (starts.isEmpty()) {
            if (hasPartTimes) {
                const auto timedPart = std::find_if(line.parts.cbegin(), line.parts.cend(),
                                                    [](const Part &p) { return p.start >= 0; });
                line.start = timedPart == line.parts.cend() ? -1 : timedPart->start;
            }
            lyrics.lines << line;
        }
        for (const qint64 start : std::as_const(starts)) {
            Line copy = line;
            // 文字の時刻は 1 回目の繰り返しのもの。2 回目以降は同じ間隔でずらす
            const qint64 shift = start - starts.first();
            copy.start = start;
            if (copy.end >= 0)
                copy.end += shift;
            for (Part &part : copy.parts) {
                if (part.start >= 0)
                    part.start += shift;
                else if (hasPartTimes)
                    part.start = start;
            }
            lyrics.lines << copy;
        }
    }

    if (lyrics.timed()) {
        // 時刻のある歌詞では、時刻の無い行は注釈や空行なので出さない
        lyrics.lines.removeIf([](const Line &line) { return line.start < 0; });
        std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
                         [](const Line &a, const Line &b) { return a.start < b.start; });
        // LRC の offset は、正の数で歌詞を早く出す
        const auto shift = [offset](qint64 &time) {
            if (time >= 0)
                time = std::max<qint64>(0, time - offset);
        };
        for (Line &line : lyrics.lines) {
            shift(line.start);
            shift(line.end);
            for (Part &part : line.parts)
                shift(part.start);
        }
    } else {
        while (!lyrics.lines.isEmpty() && lyrics.lines.last().parts.isEmpty())
            lyrics.lines.removeLast();
    }
    return lyrics;
}

Lyrics Lyrics::parseSrt(const QString &source)
{
    static const QRegularExpression times(
        QStringLiteral(R"(^\s*(\d+):(\d\d):(\d\d)[,.](\d{1,3})\s*-->\s*(\d+):(\d\d):(\d\d)[,.](\d{1,3}))"));
    static const QRegularExpression markup(QStringLiteral(R"(<[^>]*>|\{\\[^}]*\})"));
    const auto at = [](const QRegularExpressionMatch &m, int i) {
        return ((m.captured(i).toLongLong() * 60 + m.captured(i + 1).toLongLong()) * 60
                + m.captured(i + 2).toLongLong()) * 1000 + m.captured(i + 3).leftJustified(3, QLatin1Char('0')).toLongLong();
    };
    Lyrics lyrics;
    Line line;
    QStringList words;
    const auto close = [&] {
        const QString text = words.join(QLatin1Char(' ')).remove(markup).trimmed();
        if (line.start >= 0 && !text.isEmpty()) {
            line.parts = {Part{-1, text}};
            lyrics.lines << line;
        }
        line = {};
        words.clear();
    };
    for (const QString &row : source.split(QLatin1Char('\n'))) {
        const auto match = times.match(row);
        if (match.hasMatch()) {
            close();
            line.start = at(match, 1);
            line.end = at(match, 5);
        } else if (row.trimmed().isEmpty()) {
            close();
        } else if (line.start >= 0) {
            words << row.trimmed();
        }
    }
    close();
    std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
                     [](const Line &a, const Line &b) { return a.start < b.start; });
    return lyrics;
}

Lyrics Lyrics::parseAss(const QString &source)
{
    static const QRegularExpression times(QStringLiteral(R"(^(\d+):(\d\d):(\d\d)[.:](\d{1,3})$)"));
    static const QRegularExpression block(QStringLiteral(R"(\{([^}]*)\})"));
    static const QRegularExpression beat(QStringLiteral(R"(\\[kK][fo]?(\d+))"));
    const auto at = [](const QString &text) -> qint64 {
        const auto m = times.match(text.trimmed());
        return m.hasMatch() ? ((m.captured(1).toLongLong() * 60 + m.captured(2).toLongLong()) * 60
                               + m.captured(3).toLongLong()) * 1000
                + m.captured(4).leftJustified(3, QLatin1Char('0')).toLongLong()
                            : -1;
    };
    Lyrics lyrics;
    for (const QString &row : source.split(QLatin1Char('\n'))) {
        if (!row.startsWith(QLatin1String("Dialogue:")))
            continue;
        // 10 個目が台詞。台詞の中のコンマは区切りではない
        const QString body = row.section(QLatin1Char(','), 9).trimmed();
        Line line;
        line.start = at(row.section(QLatin1Char(','), 1, 1));
        const qint64 end = at(row.section(QLatin1Char(','), 2, 2));
        if (line.start < 0)
            continue;
        qint64 next = line.start;
        qint64 start = -1;
        qsizetype from = 0;
        const auto add = [&](QString words) {
            words.replace(QLatin1String("\\N"), QLatin1String(" ")).replace(QLatin1String("\\n"), QLatin1String(" "))
                .replace(QLatin1String("\\h"), QLatin1String(" "));
            if (words.isEmpty())
                return;
            if (!line.parts.isEmpty() && line.parts.last().start == start)
                line.parts.last().text += words;
            else
                line.parts << Part{start, words};
        };
        for (auto it = block.globalMatch(body); it.hasNext();) {
            const auto tag = it.next();
            add(body.mid(from, tag.capturedStart() - from));
            for (auto beats = beat.globalMatch(tag.captured(1)); beats.hasNext();) {
                start = next;
                next += beats.next().captured(1).toLongLong() * 10;
            }
            from = tag.capturedEnd();
        }
        add(body.mid(from));
        if (line.text().trimmed().isEmpty())
            continue;
        const bool karaoke = line.parts.last().start >= 0;
        line.end = karaoke ? next : end;
        for (Part &part : line.parts) {
            if (karaoke && part.start < 0)
                part.start = line.start;
        }
        lyrics.lines << line;
    }
    std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
                     [](const Line &a, const Line &b) { return a.start < b.start; });
    return lyrics;
}

Lyrics Lyrics::parseFile(const QString &text, const QString &suffix)
{
    if (suffix.compare(QLatin1String("srt"), Qt::CaseInsensitive) == 0)
        return parseSrt(text);
    if (suffix.compare(QLatin1String("ass"), Qt::CaseInsensitive) == 0)
        return parseAss(text);
    return parse(text);
}

bool Lyrics::timed() const
{
    return std::any_of(lines.cbegin(), lines.cend(), [](const Line &line) { return line.start >= 0; });
}

int Lyrics::lineAt(qint64 time) const
{
    if (!timed())
        return -1;
    const auto next = std::upper_bound(lines.cbegin(), lines.cend(), time,
                                       [](qint64 t, const Line &line) { return t < line.start; });
    return int(next - lines.cbegin()) - 1;
}

double Lyrics::sungCharacters(int index, qint64 time) const
{
    if (index < 0 || index >= lines.size())
        return 0;
    const Line &line = lines.at(index);
    if (line.start < 0 || time < line.start)
        return 0;

    double done = 0;
    for (qsizetype i = 0; i < line.parts.size(); ++i) {
        const Part &part = line.parts.at(i);
        if (part.start < 0)
            return line.text().size(); // 行の時刻しか無い
        if (time < part.start)
            return done;
        qint64 end = line.end;
        if (i + 1 < line.parts.size())
            end = line.parts.at(i + 1).start;
        else if (end < 0 && index + 1 < lines.size())
            end = lines.at(index + 1).start;
        if (end > part.start && time < end)
            return done + double(time - part.start) / double(end - part.start) * part.text.size();
        done += part.text.size();
    }
    return done;
}

QString Lyrics::toLrc(bool karaoke) const
{
    QString result;
    for (const Line &line : lines) {
        if (line.start >= 0)
            result += QLatin1Char('[') + stamp(line.start) + QLatin1Char(']');
        for (const Part &part : line.parts) {
            if (karaoke && part.start >= 0)
                result += QLatin1Char('<') + stamp(part.start) + QLatin1Char('>');
            result += part.text;
        }
        if (karaoke && line.end >= 0)
            result += QLatin1Char('<') + stamp(line.end) + QLatin1Char('>');
        result += QLatin1Char('\n');
    }
    return result;
}

QStringList Lyrics::candidateNames(const QString &musicFileName)
{
    const QFileInfo info(musicFileName);
    QStringList names;
    // 朝.flac.lrc のように、拡張子まで残した名前もある
    for (const QString &base : {info.completeBaseName(), info.fileName()}) {
        for (const char *suffix : {".lrc", ".ass", ".srt", ".txt"})
            names << base + QLatin1String(suffix);
    }
    return names;
}

QByteArray Lyrics::guessEncoding(const QByteArray &bytes)
{
    if (const auto marked = QStringConverter::encodingForData(bytes))
        return QStringConverter::nameForEncoding(*marked);
    for (const char *name : {"UTF-8", "Shift_JIS", "EUC-JP"}) {
        QStringDecoder decoder(name);
        if (!decoder.isValid())
            continue; // この環境の Qt が知らない文字コード
        const QString text = decoder(bytes);
        if (!decoder.hasError() && !text.contains(QChar::ReplacementCharacter))
            return name;
    }
    return {};
}

QString Lyrics::decode(const QByteArray &bytes, const QByteArray &encoding)
{
    const QByteArray name = encoding.isEmpty() ? guessEncoding(bytes) : encoding;
    QStringDecoder decoder(name.constData());
    if (name.isEmpty() || !decoder.isValid())
        return QString::fromLocal8Bit(bytes);
    QString text = decoder(bytes);
    if (text.startsWith(QChar::ByteOrderMark))
        text.remove(0, 1);
    return text;
}
