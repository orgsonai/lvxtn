#include "SongEditor.h"

#include "EncodePlan.h"
#include "Encoder.h"
#include "Lyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr int kRate = 8000; // 波形の表示と、つなぎ目を探すのに足りる細かさ
constexpr int kBlock = 32;

QString text(const char *s)
{
    return QString::fromLatin1(s);
}

QStringList quiet()
{
    return {text("-hide_banner"), text("-nostdin"), text("-nostats")};
}

} // namespace

SongEditor::SongEditor(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    m_pool.setLimit(3);
    QFile saved(file);
    if (saved.open(QIODevice::ReadOnly))
        m_drafts = QJsonDocument::fromJson(saved.readAll()).object();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &SongEditor::write);
}

SongEditor::~SongEditor()
{
    write();
    if (!m_partial.isEmpty())
        QFile::remove(m_partial);
}

QJsonObject SongEditor::toJson(const State &state)
{
    QJsonArray cuts;
    for (const SongCut::Range &cut : state.cuts)
        cuts << QJsonArray{cut.from, cut.to};
    return {{text("cuts"), cuts}, {text("align"), state.align}, {text("fadeIn"), state.fadeIn},
            {text("fadeOut"), state.fadeOut}, {text("level"), state.level}, {text("levelAt"), state.levelAt},
            {text("levelBy"), state.levelBy}};
}

SongEditor::State SongEditor::fromJson(const QJsonObject &json, double length)
{
    State state;
    if (json.isEmpty())
        return state;
    for (const QJsonValue &cut : json.value(text("cuts")).toArray())
        state.cuts = SongCut::add(state.cuts, {cut.toArray().at(0).toDouble(), cut.toArray().at(1).toDouble()}, length);
    state.align = json.value(text("align")).toBool(true);
    state.fadeIn = std::clamp(json.value(text("fadeIn")).toDouble(), 0.0, 30.0);
    state.fadeOut = std::clamp(json.value(text("fadeOut")).toDouble(), 0.0, 30.0);
    const QString level = json.value(text("level")).toString();
    if (level == QLatin1String("target") || level == QLatin1String("shift"))
        state.level = level;
    state.levelAt = std::clamp(json.value(text("levelAt")).toDouble(-16), -40.0, -5.0);
    state.levelBy = std::clamp(json.value(text("levelBy")).toDouble(), -20.0, 20.0);
    return state;
}

void SongEditor::open(const QString &path)
{
    if (path == m_path)
        return;
    close();
    m_path = path;
    m_place = std::make_unique<QTemporaryDir>();
    emit opened();
    emit changed();

    m_probeTask = m_pool.add(this, text("ffprobe"), MediaInfo::probeArguments(path), [this](const TaskPool::Result &result) {
        m_probeTask = 0;
        const auto info = result.ok ? MediaInfo::parseProbe(result.output) : std::nullopt;
        if (!info || !info->hasAudio) {
            giveUp(result.missing ? tr("ffmpeg が見つかりません。FFmpeg を入れてください。") : tr("この曲は読めませんでした。"));
            return;
        }
        m_info = *info;
        m_timedLyrics = Lyrics::parse(MediaInfo::parseLyrics(result.output)).timed();
        m_probed = true;
        loaded();
    });
    m_readTask = m_pool.add(this, text("ffmpeg"),
                            quiet() + QStringList{text("-loglevel"), text("error"), text("-i"), text("file:") + path, text("-map"), text("0:a:0"),
                                                  text("-ac"), text("1"), text("-ar"), QString::number(kRate), text("-f"), text("s16le"), text("pipe:1")},
                            [this](const TaskPool::Result &result) {
                                m_readTask = 0;
                                if (result.output.size() < kRate / 5) {
                                    giveUp(result.missing ? tr("ffmpeg が見つかりません。FFmpeg を入れてください。") : tr("この曲は読めませんでした。"));
                                    return;
                                }
                                m_sound = result.output;
                                loaded();
                            });
}

void SongEditor::giveUp(const QString &reason)
{
    close();
    emit failed(reason);
}

void SongEditor::loaded()
{
    if (!m_probed || m_sound.isEmpty())
        return;
    const auto *samples = reinterpret_cast<const qint16 *>(m_sound.constData());
    const qsizetype count = m_sound.size() / 2;
    m_length = double(count) / kRate;
    m_blocks.reserve(count / kBlock + 1);
    for (qsizetype i = 0; i < count; i += kBlock) {
        const auto [low, high] = std::minmax_element(samples + i, samples + std::min(count, i + kBlock));
        m_blocks << std::pair(*low, *high);
    }
    m_now = fromJson(m_drafts.value(m_path).toObject(), m_length);
    m_ready = true;
    update();
}

void SongEditor::close()
{
    if (m_path.isEmpty())
        return;
    write();
    for (int *task : {&m_probeTask, &m_readTask, &m_renderTask}) {
        if (*task)
            m_pool.cancel(*task);
        *task = 0;
    }
    m_path.clear();
    m_probed = m_ready = false;
    m_info = {};
    m_timedLyrics = false;
    m_sound.clear();
    m_blocks.clear();
    m_length = 0;
    m_now = {};
    m_undo.clear();
    m_redo.clear();
    m_lastWhat.clear();
    m_seams.clear();
    m_pieces.clear();
    m_rendered.clear();
    m_renderedKey.clear();
    m_measuredKey.clear();
    m_place.reset();
    emit opened();
    emit changed();
    emit previewChanged();
}

void SongEditor::write()
{
    m_later.stop();
    if (!m_dirty)
        return;
    m_dirty = false;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(m_drafts).toJson(QJsonDocument::Compact)) >= 0)
        file.commit();
}

void SongEditor::change(const State &next, const QString &what)
{
    if (!m_ready || next == m_now)
        return;
    if (what.isEmpty() || what != m_lastWhat)
        m_undo << m_now;
    m_lastWhat = what;
    m_redo.clear();
    m_now = next;
    update();
}

void SongEditor::update()
{
    const SongCut::Sound sound{reinterpret_cast<const qint16 *>(m_sound.constData()), m_sound.size() / 2, kRate};
    m_seams.clear();
    const QList<SongCut::Range> &cuts = m_now.cuts;
    for (qsizetype i = 0; i < cuts.size(); ++i) {
        if (cuts[i].from <= 0 || cuts[i].to >= m_length) {
            m_seams << SongCut::Seam{cuts[i].from, cuts[i].to, 0, 0, 0}; // 始めか終わり。つなぐ相手がいない
            continue;
        }
        const double limit = (i + 1 < cuts.size() ? cuts[i + 1].from : m_length) - 0.02;
        m_seams << SongCut::join(sound, cuts[i], limit, m_now.align);
    }
    m_pieces = SongCut::pieces(cuts, m_seams, m_length);

    if (touched())
        m_drafts.insert(m_path, toJson(m_now));
    else
        m_drafts.remove(m_path);
    m_dirty = true;
    m_later.start();
    if (m_renderTask) { // 前の形で作っていた
        m_pool.cancel(m_renderTask);
        m_renderTask = 0;
    }
    emit changed();
    emit previewChanged();
}

void SongEditor::remove(double from, double to)
{
    State next = m_now;
    next.cuts = SongCut::add(next.cuts, {from, to}, m_length);
    if (SongCut::lengthOf(SongCut::pieces(next.cuts, {}, m_length)) < 0.05) {
        emit failed(tr("全部は消せません。"));
        return;
    }
    change(next);
}

bool SongEditor::keep(double from, double to)
{
    if (from > to)
        std::swap(from, to);
    State next = m_now;
    if (!next.cuts.isEmpty()) {
        next.cuts = SongCut::giveBack(next.cuts, {from, to}, m_length);
    } else if (to - from >= 0.05) {
        next.cuts = SongCut::add(next.cuts, {0, from}, m_length);
        next.cuts = SongCut::add(next.cuts, {to, m_length}, m_length);
    }
    if (next == m_now)
        return false;
    change(next);
    return true;
}

void SongEditor::restore(int cut)
{
    if (cut < 0 || cut >= m_now.cuts.size())
        return;
    State next = m_now;
    next.cuts.removeAt(cut);
    change(next);
}

void SongEditor::set(const QString &key, const QVariant &value)
{
    QJsonObject json = toJson(m_now);
    if (!json.contains(key) || key == QLatin1String("cuts"))
        return;
    json.insert(key, QJsonValue::fromVariant(value));
    change(fromJson(json, m_length), key);
}

void SongEditor::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo << m_now;
    m_now = m_undo.takeLast();
    m_lastWhat.clear();
    update();
}

void SongEditor::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo << m_now;
    m_now = m_redo.takeLast();
    m_lastWhat.clear();
    update();
}

void SongEditor::reset()
{
    change({});
}

QVariantList SongEditor::cuts() const
{
    QVariantList list;
    for (qsizetype i = 0; i < m_now.cuts.size(); ++i) {
        const SongCut::Seam seam = m_seams.value(i);
        list << QVariantMap{{text("from"), seam.left},
                            {text("to"), seam.right},
                            {text("joined"), seam.left > 0 && seam.right < m_length},
                            {text("shift"), seam.shift},
                            {text("match"), std::clamp(seam.match, 0.0, 1.0)},
                            {text("at"), toResult(seam.right)}};
    }
    return list;
}

QVariantMap SongEditor::options() const
{
    QVariantMap map = toJson(m_now).toVariantMap();
    map.remove(text("cuts"));
    return map;
}

QVariant SongEditor::loudness() const
{
    return m_ready && m_measuredKey == measureKey() && m_measured.lufs > -70 ? QVariant(m_measured.lufs) : QVariant();
}

std::pair<float, float> SongEditor::span(double from, double to) const
{
    const auto *samples = reinterpret_cast<const qint16 *>(m_sound.constData());
    const qsizetype count = m_sound.size() / 2;
    const qsizetype a = std::clamp<qsizetype>(qsizetype(from * kRate), 0, count);
    const qsizetype b = std::clamp<qsizetype>(std::max(a + 1, qsizetype(std::ceil(to * kRate))), 0, count);
    if (a >= b)
        return {0, 0};
    int low = 32767;
    int high = -32768;
    if (b - a >= 4 * kBlock) {
        for (qsizetype i = a / kBlock; i <= (b - 1) / kBlock; ++i) {
            low = std::min<int>(low, m_blocks[i].first);
            high = std::max<int>(high, m_blocks[i].second);
        }
    } else {
        for (qsizetype i = a; i < b; ++i) {
            low = std::min<int>(low, samples[i]);
            high = std::max<int>(high, samples[i]);
        }
    }
    return {low / 32768.0f, high / 32768.0f};
}

QString SongEditor::graph(const QString &tail) const
{
    return SongCut::graph(m_pieces, m_length, m_now.fadeIn, m_now.fadeOut, tail);
}

QString SongEditor::key() const
{
    return graph() + QLatin1Char('|') + m_now.level + QLatin1Char('|')
        + (m_now.level == QLatin1String("target")      ? QString::number(m_now.levelAt)
               : m_now.level == QLatin1String("shift") ? QString::number(m_now.levelBy)
                                                       : QString());
}

QString SongEditor::previewFile() const
{
    if (!m_ready)
        return {};
    if (!touched())
        return m_path;
    return m_renderedKey == key() ? m_rendered : QString();
}

void SongEditor::withLevel(int *task, std::function<void(const QString &)> then)
{
    if (m_now.level != QLatin1String("target")) {
        then(m_now.level == QLatin1String("shift") ? Loudness::filter(m_now.levelBy, true) : QString());
        return;
    }
    const auto give = [target = m_now.levelAt, then](const Loudness::Track &track) {
        const double gain = track.lufs > -70 ? std::clamp(target - track.lufs, -40.0, 20.0) : 0;
        then(Loudness::filter(gain, track.truePeak + gain > Loudness::Options().ceiling));
    };
    const QString shape = measureKey();
    if (m_measuredKey == shape) {
        give(m_measured);
        return;
    }
    // 切った後の大きさで決める。静かな前奏を消すと、残りの大きさは変わる
    *task = m_pool.add(this, text("ffmpeg"),
                       quiet() + QStringList{text("-i"), text("file:") + m_path, text("-filter_complex"),
                                             graph(text("ebur128=peak=true:framelog=quiet")), text("-map"), text("[out]"),
                                             text("-f"), text("null"), text("-")},
                       [this, task, shape, give](const TaskPool::Result &result) {
                           *task = 0;
                           const auto track = result.ok ? MediaInfo::parseLoudness(result.log) : std::nullopt;
                           if (!track) {
                               emit previewChanged();
                               emit savingChanged();
                               emit failed(tr("音量を測れませんでした。"));
                               return;
                           }
                           m_measured = *track;
                           m_measuredKey = shape;
                           give(*track);
                           emit previewChanged();
                       });
}

void SongEditor::prepare()
{
    if (!m_ready || m_renderTask)
        return;
    if (!previewFile().isEmpty()) {
        emit prepared();
        return;
    }
    withLevel(&m_renderTask, [this, wanted = key()](const QString &level) {
        const QString file = m_place->filePath(QStringLiteral("%1.flac").arg(++m_renders));
        m_renderTask = m_pool.add(this, text("ffmpeg"),
                                  quiet() + QStringList{text("-loglevel"), text("error"), text("-y"), text("-i"), text("file:") + m_path,
                                                        text("-filter_complex"), graph(level), text("-map"), text("[out]"), text("-c:a"),
                                                        text("flac"), text("-compression_level"), text("0"), text("file:") + file},
                                  [this, wanted, file](const TaskPool::Result &result) {
                                      m_renderTask = 0;
                                      if (!result.ok) {
                                          QFile::remove(file);
                                          emit previewChanged();
                                          emit failed(tr("つないだ音を作れませんでした。%1")
                                                          .arg(QString::fromUtf8(result.log).trimmed().section(QLatin1Char('\n'), -1)));
                                          return;
                                      }
                                      if (!m_rendered.isEmpty())
                                          QFile::remove(m_rendered);
                                      m_rendered = file;
                                      m_renderedKey = wanted;
                                      emit previewChanged();
                                      emit prepared();
                                  });
    });
    emit previewChanged();
}

QVariantList SongEditor::formats() const
{
    return Encoder::formats();
}

QVariantMap SongEditor::saveOptions() const
{
    QVariantMap map{{text("format"), QString()}, {text("bitrate"), 0}};
    map.insert(QSettings().value(text("songEdit")).toMap());
    return map;
}

QString SongEditor::formatFor(const QVariantMap &options) const
{
    const QString wanted = options.value(text("format")).toString();
    if (!wanted.isEmpty())
        return EncodePlan::format(wanted).id;
    if (m_info.codec.startsWith(QLatin1String("pcm_")))
        return text("wav");
    for (const EncodePlan::Format &format : EncodePlan::formats()) {
        if (format.id == m_info.codec)
            return format.id;
    }
    return text("flac");
}

int SongEditor::bitrateFor(const QVariantMap &options) const
{
    const EncodePlan::Format &format = EncodePlan::format(formatFor(options));
    if (format.lossless)
        return 0;
    if (const int wanted = options.value(text("bitrate")).toInt(); wanted > 0)
        return wanted;
    if (m_info.bits > 0 || m_info.bitrate <= 0) // 元が圧縮されていない
        return format.defaultBitrate;
    int rate = m_info.bitrate;
    if (format.id == QLatin1String("mp3")) {
        // MP3 で選べる値のうち、元を下回らない一番小さいもの。わずかな端数は切り捨てる
        for (const int step : {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}) {
            if (step == 320 || step >= rate * 0.98) {
                rate = step;
                break;
            }
        }
    }
    if (format.id != m_info.codec)
        rate = std::min(rate, format.defaultBitrate);
    return std::clamp(rate, format.id == QLatin1String("vorbis") ? 64 : 32, 320);
}

double SongEditor::originalSize() const
{
    return m_path.isEmpty() ? 0 : double(QFileInfo(m_path).size());
}

QUrl SongEditor::suggested(const QVariantMap &options) const
{
    if (m_path.isEmpty())
        return {};
    const QFileInfo file(m_path);
    QDir dir = file.dir();
    if (!QFileInfo(dir.absolutePath()).isWritable()) {
        dir = QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QStringLiteral("/lvxtn"));
        dir.mkpath(QStringLiteral("."));
    }
    const QString suffix = EncodePlan::format(formatFor(options)).suffix;
    const QString base = tr("%1 編集").arg(file.completeBaseName());
    QString path = dir.absoluteFilePath(base + QLatin1Char('.') + suffix);
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = dir.absoluteFilePath(QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(suffix));
    return QUrl::fromLocalFile(path);
}

void SongEditor::save(const QVariantMap &options, const QUrl &place)
{
    if (!m_ready || saving())
        return;
    QString target = (place.isEmpty() ? suggested(options) : place).toLocalFile();
    if (target.isEmpty())
        return;
    QString format = formatFor(options);
    int bitrate = bitrateFor(options);
    // 選んだ場所の拡張子が、形式より優先。知らない拡張子なら、後ろに足す
    const QString suffix = QFileInfo(target).suffix().toLower();
    if (suffix != EncodePlan::format(format).suffix) {
        const auto &all = EncodePlan::formats();
        const auto same = std::find_if(all.cbegin(), all.cend(), [&](const EncodePlan::Format &f) { return f.suffix == suffix; });
        if (same != all.cend()) {
            format = same->id;
            bitrate = bitrateFor({{text("format"), format}});
        } else {
            target += QLatin1Char('.') + EncodePlan::format(format).suffix;
            if (QFileInfo::exists(target)) { // 選ぶ画面で確かめたのとは、別の名前になった
                emit failed(tr("同じ名前のファイルがあります: %1").arg(target));
                return;
            }
        }
    }
    if (QFileInfo::exists(target) && QFileInfo(target).canonicalFilePath() == QFileInfo(m_path).canonicalFilePath()) {
        emit failed(tr("元の曲には上書きしません。別の名前にしてください。"));
        return;
    }
    if (!QFileInfo(QFileInfo(target).absolutePath()).isWritable()) {
        emit failed(tr("保存先に書き込めません: %1").arg(QFileInfo(target).absolutePath()));
        return;
    }
    QSettings().setValue(text("songEdit"), options);
    m_progress = 0;
    // 測っている間に編集や画面が変わっても、頼まれた時の形で書き出す
    withLevel(&m_saveTask, [this, format, bitrate, target, source = m_path, info = m_info, shape = m_pieces, whole = m_length, now = m_now,
                            timed = m_timedLyrics](const QString &level) {
        EncodePlan::Settings settings;
        settings.format = format;
        settings.bitrate = bitrate;
        settings.bits = info.bits > 16 ? 24 : 16; // 音量を変えると細かい数になるが、元より細かくは残さない
        EncodePlan::Source song;
        song.path = source;
        song.info = info;
        song.graph = SongCut::graph(shape, whole, now.fadeIn, now.fadeOut, level);
        song.dropLyrics = timed && !now.cuts.isEmpty(); // 時刻が合わなくなる
        const QFileInfo file(target);
        m_partial = file.dir().absoluteFilePath(QLatin1Char('.') + file.fileName() + QStringLiteral(".part"));
        m_saveTask = m_pool.add(this, text("ffmpeg"), EncodePlan::songArguments(song, settings, m_partial),
            [this, target](const TaskPool::Result &result) {
                m_saveTask = 0;
                QString reason = QString::fromUtf8(result.log).trimmed().section(QLatin1Char('\n'), -1);
                const bool done = result.ok && QFileInfo(m_partial).size() > 0
                    && std::rename(QFile::encodeName(m_partial).constData(), QFile::encodeName(target).constData()) == 0;
                if (!done)
                    QFile::remove(m_partial);
                m_partial.clear();
                emit savingChanged();
                if (done)
                    emit saved(target);
                else
                    emit failed(tr("書き出せませんでした。%1").arg(reason));
            },
            [this, total = SongCut::lengthOf(shape)](const QByteArray &output) {
                if (const auto seconds = MediaInfo::parseProgress(output)) {
                    m_progress = std::clamp(*seconds / total, 0.0, 1.0);
                    emit savingChanged();
                }
            });
        emit savingChanged();
    });
    emit savingChanged();
}

void SongEditor::stopSaving()
{
    if (!m_saveTask)
        return;
    m_pool.cancel(m_saveTask);
    m_saveTask = 0;
    if (!m_partial.isEmpty())
        QFile::remove(m_partial);
    m_partial.clear();
    emit savingChanged();
}
