#include "SongDetails.h"

#include "Remote.h"

#include "MediaInfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStringDecoder>

#include <cmath>
#include <utility>

namespace {

constexpr qint64 largest = 2 * 1024 * 1024; // 歌詞にしては大きすぎるファイルは読まない

qint64 ms(double seconds)
{
    return qint64(std::llround(seconds * 1000));
}

// 大文字と小文字を区別せずに、フォルダの中から探す
QString besides(const QDir &dir, const QStringList &files, const QStringList &names)
{
    for (const QString &name : names) {
        for (const QString &file : files) {
            if (file.compare(name, Qt::CaseInsensitive) == 0)
                return dir.absoluteFilePath(file);
        }
    }
    return {};
}

} // namespace

SongDetails::SongDetails(QObject *parent)
    : QObject(parent)
{
}

SongDetails::~SongDetails()
{
    stop();
}

QString SongDetails::decode(const QByteArray &bytes)
{
    if (const auto marked = QStringConverter::encodingForData(bytes))
        return QStringDecoder(*marked)(bytes);
    for (const char *name : {"UTF-8", "Shift_JIS", "EUC-JP"}) {
        QStringDecoder decoder(name);
        if (!decoder.isValid())
            continue; // この環境の Qt が知らない文字コード
        const QString text = decoder(bytes);
        if (!decoder.hasError() && !text.contains(QChar::ReplacementCharacter))
            return text;
    }
    return QString::fromLocal8Bit(bytes);
}

void SongDetails::open(const QString &path, bool part)
{
    if (path == m_path && part == m_part)
        return;
    stop();
    m_part = part;
    m_path = path;
    m_title.clear();
    m_artist.clear();

    const QDir dir = QFileInfo(path).dir();
    const QStringList files = dir.entryList(QDir::Files);
    Lyrics lyrics;
    const QStringList names = part ? QStringList() : Lyrics::candidateNames(path);
    for (const QString &name : names) {
        QFile file(besides(dir, files, {name}));
        if (file.fileName().isEmpty() || file.size() > largest || !file.open(QIODevice::ReadOnly))
            continue;
        lyrics = Lyrics::parseFile(decode(file.readAll()), QFileInfo(name).suffix());
        if (!lyrics.lines.isEmpty())
            break;
    }
    setLyrics(lyrics);

    QStringList pictures;
    for (const char *name : {"cover", "folder", "front"}) {
        for (const char *suffix : {".jpg", ".jpeg", ".png", ".webp"})
            pictures << QLatin1String(name) + QLatin1String(suffix);
    }
    // 前の曲のジャケットは、次が決まるまで残す。替わる瞬間に消えて見えるのを防ぐ
    m_folderCover = besides(dir, files, pictures);
    readInside();
}

void SongDetails::reload()
{
    const QString path = m_path;
    m_path.clear();
    open(path, m_part);
}

void SongDetails::readInside()
{
    if (Remote::isAddress(m_path)) { // 調べるためだけに、もう 1 本つながない
        setCover({});
        return;
    }
    run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(m_path), [this](bool, const QByteArray &json) {
        if (m_lyrics.lines.isEmpty() && !m_part) {
            const QString inside = MediaInfo::parseLyrics(json);
            if (!inside.isEmpty())
                setLyrics(Lyrics::parse(inside));
        }
        const auto info = MediaInfo::parseProbe(json);
        if (info && !m_part) {
            m_title = info->title;
            m_artist = info->artist;
            emit namesChanged();
        }
        if (info && info->hasCover)
            readCover();
        else
            setCover(m_folderCover);
    });
}

void SongDetails::readCover()
{
    if (!m_covers)
        m_covers = std::make_unique<QTemporaryDir>();
    if (!m_covers->isValid()) {
        setCover(m_folderCover);
        return;
    }
    // 名前を毎回変える。同じ名前だと、画面が前の絵を使い回す
    const QString file = m_covers->filePath(QString::number(++m_number));
    run(QStringLiteral("ffmpeg"),
        {QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"),
         QStringLiteral("file:") + m_path, QStringLiteral("-an"), QStringLiteral("-map"), QStringLiteral("0:v:0"),
         QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-c"), QStringLiteral("copy"),
         QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("file:") + file},
        [this, file](bool ok, const QByteArray &) {
            setCover(ok && QFileInfo(file).size() > 0 ? file : m_folderCover);
        });
}

void SongDetails::run(const QString &program, const QStringList &arguments,
                      std::function<void(bool, const QByteArray &)> done)
{
    auto *process = new QProcess(this);
    m_process = process;
    process->setStandardInputFile(QProcess::nullDevice());
    process->setStandardErrorFile(QProcess::nullDevice());
    const auto finish = [this, process, done = std::move(done)](bool ok) {
        if (m_process != process)
            return;
        m_process = nullptr;
        process->deleteLater();
        done(ok, process->readAllStandardOutput());
        if (!m_process)
            emit loadingChanged();
    };
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    emit loadingChanged();
    process->start(program, arguments);
}

void SongDetails::stop()
{
    if (QProcess *process = std::exchange(m_process, nullptr)) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(500);
        process->deleteLater();
    }
}

void SongDetails::setLyrics(const Lyrics &lyrics)
{
    m_lyrics = lyrics;
    m_timed = lyrics.timed();
    m_lines.clear();
    for (const Lyrics::Line &line : lyrics.lines)
        m_lines << line.text();
    emit lyricsChanged();
}

void SongDetails::setCover(const QString &file)
{
    const QUrl url = file.isEmpty() ? QUrl() : QUrl::fromLocalFile(file);
    if (m_cover == url)
        return;
    const QString before = m_cover.toLocalFile();
    m_cover = url;
    emit coverChanged();
    if (m_covers && QFileInfo(before).absolutePath() == QFileInfo(m_covers->path()).absoluteFilePath())
        QFile::remove(before);
}

int SongDetails::lineAt(double seconds) const
{
    return m_lyrics.lineAt(ms(seconds));
}

double SongDetails::startOf(int line) const
{
    const qint64 start = line >= 0 && line < m_lyrics.lines.size() ? m_lyrics.lines[line].start : -1;
    return start < 0 ? -1 : double(start) / 1000;
}

bool SongDetails::karaoke(int line) const
{
    if (line < 0 || line >= m_lyrics.lines.size())
        return false;
    const QList<Lyrics::Part> &parts = m_lyrics.lines[line].parts;
    return !parts.isEmpty() && parts.last().start >= 0;
}

QString SongDetails::colored(int line, double seconds, const QColor &sung, const QColor &rest) const
{
    if (line < 0 || line >= m_lines.size())
        return {};
    const QString &text = m_lines[line];
    const double done = m_lyrics.sungCharacters(line, ms(seconds));
    qsizetype from = std::min<qsizetype>(qsizetype(done), text.size());
    double part = done - double(from);
    if (from < text.size() && text[from].isLowSurrogate()) {
        --from; // 2 つで 1 文字のものは、途中で切らない
        part = 0.5 + part / 2;
    }
    const qsizetype width = from + 1 < text.size() && text[from].isHighSurrogate() ? 2 : 1;
    const auto paint = [](const QString &words, const QColor &color) {
        return words.isEmpty() ? QString()
                               : QStringLiteral("<font color=\"%1\">").arg(color.name()) + words.toHtmlEscaped()
                + QStringLiteral("</font>");
    };
    const auto mix = [part](double a, double b) { return float(a + (b - a) * part); };
    const QColor now = QColor::fromRgbF(mix(rest.redF(), sung.redF()), mix(rest.greenF(), sung.greenF()),
                                        mix(rest.blueF(), sung.blueF()));
    return paint(text.left(from), sung) + paint(text.mid(from, width), now) + paint(text.mid(from + width), rest);
}
