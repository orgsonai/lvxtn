#include "LyricMaker.h"

#include "SongDetails.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr int kDrafts = 200;

qint64 ms(double seconds) { return std::max<qint64>(0, std::llround(seconds * 1000)); }

QByteArray readAll(const QString &path)
{
    QFile in(path);
    return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}

bool writeAll(const QString &path, const QByteArray &bytes)
{
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}

} // namespace

QStringList LyricMaker::split(const QString &text)
{
    static const QString small = QStringLiteral("ぁぃぅぇぉゃゅょゎァィゥェォャュョヮ"); // 前の字と一緒に歌う
    static const QString opening = QStringLiteral("「『（(【〈《“‘[");
    const auto wide = [](QChar c) {
        const char16_t u = c.unicode();
        return (u >= 0x3040 && u <= 0x30ff) || (u >= 0x3400 && u <= 0x9fff) || (u >= 0xac00 && u <= 0xd7af)
            || (u >= 0xf900 && u <= 0xfaff) || (u >= 0xff66 && u <= 0xff9d) || c.isHighSurrogate() || u == 0x3005;
    };
    QStringList units;
    QString waiting; // 開きかっこは、次の字の頭に付ける
    bool joined = false; // 前のまとまりに、まだ続けられる（英語の途中）
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    qsizetype from = 0;
    while (finder.toNextBoundary() > 0) {
        const QString one = text.mid(from, finder.position() - from);
        from = finder.position();
        const QChar c = one[0];
        if (c.isSpace()) {
            if (!units.isEmpty())
                units.last() += one;
            joined = false;
        } else if (opening.contains(c)) {
            waiting += one;
            joined = false;
        } else if (wide(c)) {
            if (!units.isEmpty() && waiting.isEmpty() && small.contains(c))
                units.last() += one;
            else
                units << std::exchange(waiting, {}) + one;
            joined = false;
        } else if (c.isLetterOrNumber()) {
            if (joined && !units.isEmpty())
                units.last() += one;
            else
                units << std::exchange(waiting, {}) + one;
            joined = true;
        } else { // 句読点や記号は、前に付ける。don't の ' では切らない
            if (units.isEmpty())
                waiting += one;
            else
                units.last() += one;
            joined = joined && (c == QLatin1Char('\'') || c == QChar(0x2019) || c == QLatin1Char('-'));
        }
    }
    if (!waiting.isEmpty() && units.isEmpty())
        units << waiting;
    else if (!waiting.isEmpty())
        units.last() += waiting;
    return units;
}

QString LyricMaker::Row::text() const
{
    QString result;
    for (const Unit &unit : units)
        result += unit.text;
    return result;
}

bool LyricMaker::Row::complete() const
{
    return traced() || std::all_of(units.cbegin(), units.cend(), [](const Unit &unit) { return unit.start >= 0; });
}

void LyricMaker::shift(Row &row, qint64 by)
{
    const auto move = [by](qint64 &time) {
        if (time >= 0)
            time = std::max<qint64>(0, time + by);
    };
    move(row.start);
    move(row.end);
    for (Unit &unit : row.units)
        move(unit.start);
}

bool LyricMaker::finished(const Row &row) const
{
    return m_stage == 3 ? row.traced() : m_stage == 2 ? row.complete() : row.start >= 0;
}

LyricMaker::Row LyricMaker::makeRow(const QString &text)
{
    Row row;
    for (const QString &unit : split(text.trimmed()))
        row.units << Unit{unit, -1};
    return row;
}

LyricMaker::LyricMaker(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    m_drafts = QJsonDocument::fromJson(readAll(m_file)).object();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &LyricMaker::write);
}

LyricMaker::~LyricMaker()
{
    if (m_later.isActive())
        write();
}

void LyricMaker::open(const QString &path, const Lyrics &lyrics)
{
    close();
    m_path = path;
    const QJsonArray draft = m_drafts.value(path).toObject().value(QStringLiteral("lines")).toArray();
    for (const QJsonValue &value : draft) {
        const QJsonObject o = value.toObject();
        Row row;
        row.start = qint64(o.value(QStringLiteral("start")).toDouble(-1));
        row.end = qint64(o.value(QStringLiteral("end")).toDouble(-1));
        for (const QJsonValue &u : o.value(QStringLiteral("units")).toArray())
            row.units << Unit{u.toArray().at(0).toString(), qint64(u.toArray().at(1).toDouble(-1))};
        m_now.lines << row;
    }
    if (draft.isEmpty()) {
        for (const Lyrics::Line &line : lyrics.lines) {
            Row row = makeRow(line.text());
            row.start = line.start;
            row.end = line.end;
            // もとの区切りの頭と重なる文字だけ、時刻を引き継ぐ
            qsizetype place = 0;
            const QString text = line.text();
            const qsizetype skipped = text.size() - QStringView(text).trimmed().size()
                - (text.size() - (text.lastIndexOf(QRegularExpression(QStringLiteral("\\S"))) + 1));
            for (Unit &unit : row.units) {
                qsizetype at = 0;
                for (const Lyrics::Part &part : line.parts) {
                    if (part.start >= 0 && (at == place + skipped || (place == 0 && at < skipped)))
                        unit.start = part.start;
                    at += part.text.size();
                }
                place += unit.text.size();
            }
            m_now.lines << row;
        }
    }
    const bool timed = std::any_of(m_now.lines.cbegin(), m_now.lines.cend(), [](const Row &row) { return row.start >= 0; });
    const bool words = std::any_of(m_now.lines.cbegin(), m_now.lines.cend(), [](const Row &row) { return !row.blank(); });
    m_stage = !words ? 0 : timed && left() == 0 ? 2 : 1;
    setStage(m_stage);
    emit opened();
}

void LyricMaker::close()
{
    if (m_later.isActive())
        write();
    m_path.clear();
    m_now = {};
    m_undo.clear();
    m_stage = 1;
    ++m_revision;
    emit opened();
    emit changed();
}

int LyricMaker::next(int row, int step) const
{
    int at = row + step;
    while (at >= 0 && at < count() && m_now.lines[at].blank())
        at += step;
    return at;
}

void LyricMaker::setStage(int stage)
{
    m_stage = std::clamp(stage, 0, 3);
    // まだ付いていない最初の所から始める
    m_now.unit = 0;
    m_now.row = next(-1);
    for (int i = 0; i < count(); ++i) {
        const Row &row = m_now.lines[i];
        if (!row.blank() && !finished(row)) {
            m_now.row = i;
            if (m_stage == 2 && row.units.first().start >= 0) {
                while (row.units[m_now.unit].start >= 0)
                    ++m_now.unit;
            }
            break;
        }
    }
    ++m_revision;
    emit changed();
}

int LyricMaker::left() const
{
    return int(std::count_if(m_now.lines.cbegin(), m_now.lines.cend(), [this](const Row &row) {
        return !row.blank() && !finished(row);
    }));
}

QString LyricMaker::text() const
{
    QStringList rows;
    for (const Row &row : m_now.lines)
        rows << row.text();
    return rows.join(QLatin1Char('\n'));
}

void LyricMaker::setText(const QString &text)
{
    QList<Row> made;
    qsizetype from = 0; // 前の歌詞の、まだ使っていない所
    QStringList rows = text.split(QLatin1Char('\n'));
    while (!rows.isEmpty() && rows.last().trimmed().isEmpty())
        rows.removeLast();
    for (const QString &one : std::as_const(rows)) {
        Row row = makeRow(one);
        if (!row.blank()) {
            for (qsizetype i = from; i < m_now.lines.size(); ++i) {
                if (m_now.lines[i].text().trimmed() == row.text().trimmed()) {
                    row = m_now.lines[i];
                    from = i + 1;
                    break;
                }
            }
        }
        made << row;
    }
    if (made == m_now.lines)
        return;
    remember();
    m_now.lines = made;
    m_now.row = std::clamp(m_now.row, 0, std::max(0, count() - 1));
    m_now.unit = 0;
    touch();
}

// ---- 時刻

void LyricMaker::mark(double seconds)
{
    if (m_stage == 3) {
        setStart(seconds);
        return;
    }
    if (!valid() || m_stage == 0 || m_now.lines[m_now.row].blank())
        return;
    remember();
    Row &row = m_now.lines[m_now.row];
    const qint64 at = ms(seconds);
    if (m_stage == 1) {
        // 文字の時刻も付いていれば、一緒にずらす
        const qint64 by = row.start >= 0 ? at - row.start : 0;
        for (Unit &unit : row.units) {
            if (unit.start >= 0)
                unit.start = std::max<qint64>(0, unit.start + by);
        }
        if (row.end >= 0)
            row.end = std::max(at, row.end + by);
        row.start = at;
        m_now.row = next(m_now.row);
    } else {
        row.units[m_now.unit].start = at;
        if (m_now.unit == 0) {
            row.start = at;
            // 付け直しの時に、前の時刻が混ざらないように、後ろは消す
            for (qsizetype i = 1; i < row.units.size(); ++i)
                row.units[i].start = -1;
            row.end = -1;
        }
        if (++m_now.unit >= row.units.size()) {
            m_now.unit = 0;
            m_now.row = next(m_now.row);
        }
    }
    touch();
}

void LyricMaker::finish(double seconds)
{
    if (m_stage != 2)
        return;
    // 行の途中なら今の行、行の頭にいるなら、いま付け終わった前の行
    const int row = m_now.unit > 0 ? m_now.row : next(m_now.row, -1);
    if (row < 0 || row >= count() || m_now.lines[row].start < 0)
        return;
    remember();
    m_now.lines[row].end = std::max(m_now.lines[row].start, ms(seconds));
    if (m_now.unit > 0) {
        m_now.unit = 0;
        m_now.row = next(row);
    }
    touch();
}

std::pair<int, int> LyricMaker::lastMarked() const
{
    if (valid() && !m_now.lines[m_now.row].blank()) {
        const Row &row = m_now.lines[m_now.row];
        if (m_stage == 2 ? row.units[m_now.unit].start >= 0 : row.start >= 0)
            return {m_now.row, m_now.unit}; // 選んだ所に、もう付いている
        if (m_stage == 2 && m_now.unit > 0)
            return {m_now.row, m_now.unit - 1};
    }
    const int before = next(m_now.row, -1);
    if (before < 0 || before >= count() || m_now.lines[before].start < 0)
        return {-1, -1};
    return {before, m_stage == 2 ? int(m_now.lines[before].units.size()) - 1 : 0};
}

void LyricMaker::nudge(double seconds)
{
    const auto [at, unit] = lastMarked();
    if (at < 0 || m_stage == 0)
        return;
    remember();
    Row &row = m_now.lines[at];
    const qint64 by = std::llround(seconds * 1000);
    if (m_stage != 2) {
        shift(row, by);
    } else {
        qint64 &start = row.units[unit].start;
        if (start >= 0)
            start = std::max<qint64>(0, start + by);
        if (unit == 0)
            row.start = row.units[0].start;
    }
    touch();
}

// ---- なぞる

qint64 LyricMaker::edge(const Row &row, int i)
{
    const int count = int(row.units.size());
    if (i <= 0)
        return row.units.isEmpty() ? row.start : std::max(row.start, row.units.first().start);
    int before = std::min(i, count);
    while (before > 0 && (before == count ? row.end : row.units[before].start) < 0)
        --before;
    const qint64 from = before == count ? row.end : before == 0 ? edge(row, 0) : row.units[before].start;
    if (before == i || from < 0)
        return from;
    int after = i + 1;
    while (after < count && row.units[after].start < 0)
        ++after;
    const qint64 to = after >= count ? row.end : row.units[after].start;
    if (to < 0)
        return -1;
    // 1 度になぞった所の途中。字の数で割る
    const auto letters = [&row](int first, int last) {
        qsizetype sum = 0;
        for (int n = first; n < last; ++n)
            sum += row.units[n].text.size();
        return double(sum);
    };
    return from + std::llround(double(to - from) * letters(before, i) / letters(before, std::min(after, count)));
}

double LyricMaker::startOf(int row) const
{
    if (row < 0 || row >= count())
        return -1;
    if (m_now.lines[row].start >= 0)
        return double(m_now.lines[row].start) / 1000;
    const int before = next(row, -1);
    return before >= 0 && m_now.lines[before].end >= 0 ? double(m_now.lines[before].end) / 1000 : -1;
}

void LyricMaker::setStart(double seconds)
{
    if (!valid() || m_now.lines[m_now.row].blank())
        return;
    remember();
    Row &row = m_now.lines[m_now.row];
    if (row.start >= 0)
        shift(row, ms(seconds) - row.start);
    row.start = ms(seconds);
    touch();
}

QVariantMap LyricMaker::reach(int from, int to) const
{
    if (!valid() || m_now.lines[m_now.row].blank())
        return {};
    const Row &row = m_now.lines[m_now.row];
    const int last = int(row.units.size()) - 1;
    if (from > to)
        std::swap(from, to);
    from = std::clamp(from, 0, last);
    to = std::clamp(to, 0, last);
    while (from > 0 && edge(row, from) < 0)
        --from; // まだ決めていない所を飛ばせないので、続きの所から
    const double start = from == 0 ? startOf(m_now.row) : double(edge(row, from)) / 1000;
    const qint64 end = edge(row, to + 1);
    const bool known = end >= 0 && row.units.first().start >= 0;
    return {{QStringLiteral("from"), from}, {QStringLiteral("to"), to}, {QStringLiteral("start"), start},
            {QStringLiteral("length"), known ? double(end) / 1000 - start : -1.0}};
}

bool LyricMaker::trace(int from, int to, double seconds)
{
    const QVariantMap found = reach(from, to);
    const qint64 length = std::llround(seconds * 1000);
    if (found.isEmpty() || length < 10 || found.value(QStringLiteral("start")).toDouble() < 0)
        return false;
    from = found.value(QStringLiteral("from")).toInt();
    to = found.value(QStringLiteral("to")).toInt();
    remember();
    Row &row = m_now.lines[m_now.row];
    const int count = int(row.units.size());
    const qint64 start = ms(found.value(QStringLiteral("start")).toDouble());
    const qint64 before = found.value(QStringLiteral("length")).toDouble() < 0 ? -1 : edge(row, to + 1);
    const qint64 end = start + length;
    // 後ろにもう付いている分は、延びた・縮んだ分だけずらす
    if (before >= 0) {
        for (int i = to + 1; i < count; ++i) {
            if (row.units[i].start >= 0)
                row.units[i].start += end - before;
        }
        if (row.end >= 0)
            row.end += end - before;
    }
    if (from == 0)
        row.start = start;
    row.units[from].start = start;
    for (int i = from + 1; i <= to; ++i)
        row.units[i].start = -1;
    if (to + 1 < count) {
        row.units[to + 1].start = end;
    } else {
        row.end = end;
        if (const int after = next(m_now.row); before < 0 && after < this->count())
            m_now.row = after;
    }
    touch();
    return true;
}

QVariantList LyricMaker::units() const
{
    QVariantList list;
    if (!valid())
        return list;
    const Row &row = m_now.lines[m_now.row];
    for (int i = 0; i < row.units.size(); ++i)
        list << QVariantMap{{QStringLiteral("text"), row.units[i].text},
                            {QStringLiteral("traced"), row.units.first().start >= 0 && edge(row, i + 1) >= 0}};
    return list;
}

double LyricMaker::sung(int index, double seconds) const
{
    if (index < 0 || index >= count() || m_now.lines[index].blank() || m_now.lines[index].units.first().start < 0)
        return 0;
    const Row &row = m_now.lines[index];
    const qint64 at = ms(seconds);
    for (int i = 0; i < row.units.size(); ++i) {
        const qint64 from = edge(row, i), to = edge(row, i + 1);
        if (from < 0 || at < from || to < 0)
            return i;
        if (at < to)
            return i + double(at - from) / double(to - from);
    }
    return double(row.units.size());
}

void LyricMaker::clearHere()
{
    if (!valid() || m_stage == 0)
        return;
    remember();
    Row &row = m_now.lines[m_now.row];
    if (m_stage == 1)
        row.start = -1;
    row.end = -1;
    for (Unit &unit : row.units)
        unit.start = -1;
    m_now.unit = 0;
    touch();
}

void LyricMaker::go(int row, int unit)
{
    if (row < 0 || row >= count() || m_now.lines[row].blank())
        return;
    m_now.row = row;
    m_now.unit = m_stage == 2 ? std::clamp(unit, 0, int(m_now.lines[row].units.size()) - 1) : 0;
    ++m_revision;
    emit changed();
}

void LyricMaker::step(int rows)
{
    int at = m_now.row;
    for (int i = 0; i < std::abs(rows); ++i)
        at = next(at, rows < 0 ? -1 : 1);
    go(at);
}

void LyricMaker::undo()
{
    if (m_undo.isEmpty())
        return;
    m_now = m_undo.takeLast();
    touch();
}

double LyricMaker::resumeAt() const
{
    // 文字を付けようとしている行の頭が分かっていれば、そこから
    if (valid() && m_now.unit == 0 && m_now.lines[m_now.row].start >= 0)
        return std::max(0.0, double(m_now.lines[m_now.row].start) / 1000 - 1.5);
    const auto [row, unit] = lastMarked();
    if (row < 0)
        return 0;
    const Row &found = m_now.lines[row];
    const qint64 at = m_stage == 2 && found.units[unit].start >= 0 ? found.units[unit].start : found.start;
    return std::max(0.0, double(at) / 1000 - 1.5);
}

QString LyricMaker::timeOf(int row) const
{
    if (row < 0 || row >= count() || m_now.lines[row].start < 0)
        return {};
    const qint64 hundredths = (m_now.lines[row].start + 5) / 10;
    return QStringLiteral("%1:%2.%3").arg(hundredths / 6000).arg(hundredths / 100 % 60, 2, 10, QLatin1Char('0'))
        .arg(hundredths % 100, 2, 10, QLatin1Char('0'));
}

int LyricMaker::rowAt(double seconds) const
{
    int found = -1;
    for (int i = 0; i < count(); ++i) {
        const qint64 start = m_now.lines[i].start;
        if (start >= 0 && start <= ms(seconds) && (found < 0 || start >= m_now.lines[found].start))
            found = i;
    }
    return found;
}

QString LyricMaker::shown(int index, const QColor &done, const QColor &rest) const
{
    if (index < 0 || index >= count())
        return {};
    const Row &row = m_now.lines[index];
    QString html;
    for (int i = 0; i < row.units.size(); ++i) {
        const Unit &unit = row.units[i];
        const bool marked = m_stage == 3 ? row.units.first().start >= 0 && edge(row, i + 1) >= 0 : m_stage == 2 ? unit.start >= 0 : row.start >= 0;
        QString words = unit.text.toHtmlEscaped();
        if (m_stage == 2 && index == m_now.row && i == m_now.unit)
            words = QStringLiteral("<u>") + words + QStringLiteral("</u>");
        html += QStringLiteral("<font color=\"%1\">%2</font>").arg((marked ? done : rest).name(), words);
    }
    return html;
}

// ---- 記録と保存

void LyricMaker::remember()
{
    m_undo << m_now;
    if (m_undo.size() > 1000)
        m_undo.removeFirst();
}

void LyricMaker::touch()
{
    ++m_revision;
    QJsonArray lines;
    for (const Row &row : std::as_const(m_now.lines)) {
        QJsonArray units;
        for (const Unit &unit : row.units)
            units << QJsonArray{unit.text, double(unit.start)};
        lines << QJsonObject{{QStringLiteral("start"), double(row.start)}, {QStringLiteral("end"), double(row.end)},
                             {QStringLiteral("units"), units}};
    }
    m_drafts.insert(m_path, QJsonObject{{QStringLiteral("when"), double(QDateTime::currentMSecsSinceEpoch())},
                                        {QStringLiteral("lines"), lines}});
    m_dirty.insert(m_path);
    m_later.start();
    emit changed();
}

void LyricMaker::write()
{
    m_later.stop();
    // 自分が変えた曲だけを、今のファイルへ入れる。別の窓（別に動いている lvxtn）が書いた分は消さない
    QJsonObject saved = QJsonDocument::fromJson(readAll(m_file)).object();
    for (const QString &path : std::exchange(m_dirty, {})) {
        if (m_drafts.contains(path))
            saved.insert(path, m_drafts.value(path));
        else
            saved.remove(path);
    }
    m_drafts = saved;
    while (m_drafts.size() > kDrafts) {
        auto oldest = m_drafts.begin();
        for (auto it = m_drafts.begin(); it != m_drafts.end(); ++it) {
            if (it.value().toObject().value(QStringLiteral("when")).toDouble()
                < oldest.value().toObject().value(QStringLiteral("when")).toDouble())
                oldest = it;
        }
        m_drafts.erase(oldest);
    }
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    writeAll(m_file, QJsonDocument(m_drafts).toJson(QJsonDocument::Compact));
}

Lyrics LyricMaker::lyrics() const
{
    Lyrics made;
    for (const Row &row : m_now.lines) {
        Lyrics::Line line;
        line.start = row.start;
        const bool karaoke = std::any_of(row.units.cbegin(), row.units.cend(), [](const Unit &unit) { return unit.start >= 0; });
        for (const Unit &unit : row.units) {
            // 時刻の無い文字は、前の文字と一緒に歌う
            if (line.parts.isEmpty())
                line.parts << Lyrics::Part{karaoke ? (unit.start >= 0 ? unit.start : row.start) : -1, unit.text};
            else if (unit.start >= 0)
                line.parts << Lyrics::Part{unit.start, unit.text};
            else
                line.parts.last().text += unit.text;
        }
        if (karaoke)
            line.end = row.end;
        made.lines << line;
    }
    return made;
}

QString LyricMaker::target() const
{
    const QFileInfo song(m_path);
    return song.dir().absoluteFilePath(song.completeBaseName() + QStringLiteral(".lrc"));
}

QString LyricMaker::save(bool karaoke)
{
    if (m_path.isEmpty())
        return {};
    const bool timed = std::any_of(m_now.lines.cbegin(), m_now.lines.cend(), [](const Row &row) { return row.start >= 0; });
    if (!timed)
        return tr("まだ時刻が付いていません。");
    const QString path = target();
    const QByteArray before = readAll(path);
    QString head; // [ti:曲名] などは残す。ずれの補正（offset）は、読んだ時に時刻へ入れてある
    static const QRegularExpression info(QStringLiteral(R"(^\s*\[([A-Za-z#]+):.*\]\s*$)"));
    for (const QString &line : SongDetails::decode(before).split(QLatin1Char('\n'))) {
        const auto match = info.match(line);
        if (match.hasMatch() && match.captured(1).compare(QLatin1String("offset"), Qt::CaseInsensitive) != 0)
            head += line.trimmed() + QLatin1Char('\n');
    }
    const QByteArray after = (head + lyrics().toLrc(karaoke)).toUtf8();
    if (QFileInfo::exists(path) && before != after) {
        // 最初の 1 回だけ控える。2 回目からは、自分で作ったものなので
        const QFileInfo song(m_path);
        const QString copy = song.dir().absoluteFilePath(song.completeBaseName() + tr(" (元の歌詞).lrc"));
        if (!QFileInfo::exists(copy) && !QFile::copy(path, copy))
            return tr("元の歌詞の控えを取れないため、保存しませんでした。");
    }
    if (!writeAll(path, after))
        return tr("%1 に書けませんでした。").arg(path);
    // 残りがある間は途中のものを覚えておく。時刻の無い行は、読み直すと消えてしまうため
    const bool whole = std::all_of(m_now.lines.cbegin(), m_now.lines.cend(),
                                   [](const Row &row) { return row.blank() || row.start >= 0; });
    if (whole && karaoke)
        m_drafts.remove(m_path);
        m_dirty.insert(m_path);
    write();
    return {};
}
