#include "SongJoiner.h"

#include "EncodePlan.h"
#include "Encoder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr int kRate = 8000;
constexpr int kBlock = 80; // 0.01 秒

QString text(const char *s)
{
    return QString::fromLatin1(s);
}

QStringList quiet()
{
    return {text("-hide_banner"), text("-nostdin"), text("-nostats")};
}

} // namespace

SongJoiner::SongJoiner(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    m_pool.setLimit(4);
    QFile saved(file);
    if (saved.open(QIODevice::ReadOnly))
        m_drafts = QJsonDocument::fromJson(saved.readAll()).object();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &SongJoiner::write);
}

SongJoiner::~SongJoiner()
{
    write();
    if (!m_partial.isEmpty())
        QFile::remove(m_partial);
}

QString SongJoiner::songKey(const Source &source)
{
    return source.start > 0 || source.end > 0 ? QStringLiteral("%1|%2|%3").arg(source.path).arg(source.start).arg(source.end) : source.path;
}

// ---- 開く・読む

void SongJoiner::open(const QString &key, const QString &name, const QList<Source> &songs)
{
    close();
    if (key.isEmpty() || songs.isEmpty())
        return;
    m_key = key;
    m_name = name;
    m_place = std::make_unique<QTemporaryDir>();
    m_listed = songs.mid(0, kMost);
    emit opened();
    for (const Source &source : std::as_const(m_listed))
        songFor(source);
    // 前に、ここで足した曲
    const QJsonObject draft = m_drafts.value(m_key).toObject();
    QJsonArray listed;
    for (const Source &source : std::as_const(m_listed))
        listed << songKey(source);
    if (draft.value(text("listed")).toArray() == listed) {
        for (const QJsonValue &added : draft.value(text("added")).toArray()) {
            if (QFileInfo(added.toString()).isFile())
                songFor({added.toString(), {}, {}, {}, 0, 0, {}});
        }
    }
    emit changed();
    if (songs.size() > kMost)
        emit failed(tr("つなげるのは %1 曲までです。前から %1 曲を並べました。").arg(kMost));
}

int SongJoiner::songFor(const Source &source)
{
    const QString key = songKey(source);
    for (int i = 0; i < m_songs.size(); ++i) {
        if (songKey(m_songs[i].source) == key)
            return i;
    }
    Song song;
    song.source = source;
    song.loudness = source.loudness;
    m_songs << song;
    load(int(m_songs.size()) - 1);
    return int(m_songs.size()) - 1;
}

void SongJoiner::load(int index)
{
    const Source source = m_songs[index].source;
    m_loading.insert(index, 2);
    m_loadTasks << m_pool.add(this, text("ffprobe"), MediaInfo::probeArguments(source.path), [this, index](const TaskPool::Result &result) {
        const auto info = result.ok ? MediaInfo::parseProbe(result.output) : std::nullopt;
        if (info && info->hasAudio)
            m_songs[index].info = *info;
        else
            m_songs[index].bad = true;
        loadedOne(index);
    });
    m_loadTasks << m_pool.add(this, text("ffmpeg"),
        quiet() + QStringList{text("-loglevel"), text("error")} + MediaInfo::rangeArguments(source.start, source.end)
            + QStringList{text("-i"), text("file:") + source.path, text("-map"), text("0:a:0"), text("-ac"), text("1"), text("-ar"),
                          QString::number(kRate), text("-f"), text("s16le"), text("pipe:1")},
        [this, index](const TaskPool::Result &result) {
            Song &song = m_songs[index];
            const auto *samples = reinterpret_cast<const qint16 *>(result.output.constData());
            const qsizetype count = result.output.size() / 2;
            song.length = double(count) / kRate;
            song.bad = song.bad || song.length < 0.1;
            song.blocks.reserve(count / kBlock + 1);
            for (qsizetype i = 0; i < count; i += kBlock) {
                const auto [low, high] = std::minmax_element(samples + i, samples + std::min(count, i + kBlock));
                song.blocks << std::pair(qint8(*low >> 8), qint8(*high >> 8));
            }
            loadedOne(index);
        });
    emit loadingChanged();
}

void SongJoiner::loadedOne(int song)
{
    if (--m_loading[song] > 0)
        return;
    m_loading.remove(song);
    emit loadingChanged();
    if (m_loading.isEmpty())
        loadedAll();
}

void SongJoiner::loadedAll()
{
    m_loadTasks.clear();
    const auto clipOf = [this](int song) {
        SongJoin::Clip clip;
        clip.id = m_nextId++;
        clip.song = song;
        clip.to = m_songs[song].length;
        return clip;
    };
    QStringList bad;
    const auto usable = [&](int song) {
        if (!m_songs[song].bad)
            return true;
        bad << QFileInfo(m_songs[song].source.path).fileName();
        return false;
    };
    if (!m_ready) {
        for (const Source &source : std::as_const(m_listed)) {
            if (const int song = songFor(source); usable(song))
                m_first.clips << clipOf(song);
        }
        if (m_first.clips.isEmpty()) {
            close();
            emit failed(tr("つなげる曲がありません。"));
            return;
        }
        m_now = fromJson(m_drafts.value(m_key).toObject()).value_or(m_first);
        for (const SongJoin::Clip &clip : std::as_const(m_now.clips))
            m_nextId = std::max(m_nextId, clip.id + 1);
        m_ready = true;
        emit changed();
    } else {
        State next = m_now;
        for (const int song : std::as_const(m_adding)) {
            if (usable(song) && next.clips.size() < kMost)
                next.clips << clipOf(song);
        }
        change(next);
    }
    m_adding.clear();
    if (!bad.isEmpty())
        emit failed(tr("読めなかった曲を外しました: %1").arg(bad.join(QStringLiteral("、"))));
}

void SongJoiner::add(const QList<QUrl> &files)
{
    if (!m_ready)
        return;
    for (const QUrl &url : files) {
        if (const QString path = url.toLocalFile(); QFileInfo(path).isFile())
            m_adding << songFor({path, {}, {}, {}, 0, 0, {}});
    }
    if (m_loading.isEmpty() && !m_adding.isEmpty())
        loadedAll();
}

void SongJoiner::close()
{
    if (m_key.isEmpty())
        return;
    write();
    stopPreparing();
    if (m_saveTask && m_partial.isEmpty())
        stopSaving(); // まだ測っている。曲の情報が無くなると続けられない
    for (const int task : std::as_const(m_loadTasks))
        m_pool.cancel(task);
    m_loadTasks.clear();
    m_loading.clear();
    m_adding.clear();
    m_key.clear();
    m_name.clear();
    m_listed.clear();
    m_songs.clear();
    m_ready = false;
    m_nextId = 1;
    m_first = m_now = {};
    m_undo.clear();
    m_redo.clear();
    m_lastWhat.clear();
    m_rendered.clear();
    m_place.reset();
    emit opened();
    emit changed();
    emit loadingChanged();
}

// ---- 途中のものを覚える

QJsonObject SongJoiner::toJson() const
{
    QJsonArray listed;
    for (const Source &source : m_listed)
        listed << songKey(source);
    QJsonArray added;
    QJsonArray clips;
    for (const SongJoin::Clip &clip : m_now.clips) {
        const QString key = songKey(m_songs[clip.song].source);
        if (!listed.contains(key) && !added.contains(key))
            added << key;
        clips << QJsonObject{{text("song"), key}, {text("lane"), clip.lane}, {text("gap"), clip.gap}, {text("from"), clip.from},
                             {text("to"), clip.to}, {text("gain"), clip.gain}, {text("fadeIn"), clip.fadeIn}, {text("fadeOut"), clip.fadeOut}};
    }
    return {{text("listed"), listed}, {text("added"), added}, {text("clips"), clips}, {text("even"), m_now.even}, {text("evenAt"), m_now.evenAt}};
}

std::optional<SongJoiner::State> SongJoiner::fromJson(const QJsonObject &json) const
{
    QJsonArray listed;
    for (const Source &source : m_listed)
        listed << songKey(source);
    if (json.isEmpty() || json.value(text("listed")).toArray() != listed)
        return std::nullopt;
    State state;
    state.even = json.value(text("even")).toBool();
    state.evenAt = std::clamp(json.value(text("evenAt")).toDouble(-16), -30.0, -6.0);
    int id = m_nextId;
    for (const QJsonValue &value : json.value(text("clips")).toArray()) {
        const QJsonObject o = value.toObject();
        const auto song = std::find_if(m_songs.cbegin(), m_songs.cend(), [&](const Song &s) { return songKey(s.source) == o.value(text("song")).toString(); });
        if (song == m_songs.cend() || song->bad)
            continue;
        SongJoin::Clip clip;
        clip.id = id++;
        clip.song = int(song - m_songs.cbegin());
        clip.lane = o.value(text("lane")).toInt();
        clip.gap = o.value(text("gap")).toDouble();
        clip.from = std::clamp(o.value(text("from")).toDouble(), 0.0, song->length - 0.05);
        clip.to = std::clamp(o.value(text("to")).toDouble(), clip.from + 0.05, song->length);
        clip.gain = std::clamp(o.value(text("gain")).toDouble(), -20.0, 20.0);
        clip.fadeIn = std::clamp(o.value(text("fadeIn")).toDouble(), 0.0, 30.0);
        clip.fadeOut = std::clamp(o.value(text("fadeOut")).toDouble(), 0.0, 30.0);
        state.clips << clip;
    }
    if (state.clips.isEmpty())
        return std::nullopt;
    state.clips = SongJoin::settled(state.clips);
    return state;
}

void SongJoiner::write()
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

// ---- 並べる

int SongJoiner::rowOf(int id) const
{
    for (int i = 0; i < m_now.clips.size(); ++i) {
        if (m_now.clips[i].id == id)
            return i;
    }
    return -1;
}

void SongJoiner::change(State next, const QString &what)
{
    next.clips = SongJoin::settled(next.clips);
    if (!m_ready || next == m_now)
        return;
    if (what.isEmpty() || what != m_lastWhat)
        m_undo << m_now;
    m_lastWhat = what;
    m_redo.clear();
    m_now = next;
    update();
}

void SongJoiner::update()
{
    if (touched())
        m_drafts.insert(m_key, toJson());
    else
        m_drafts.remove(m_key);
    m_dirty = true;
    m_later.start();
    stopPreparing(); // 前の形で作っていた
    emit changed();
}

void SongJoiner::remove(int id)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    if (m_now.clips.size() == 1) {
        emit failed(tr("全部は外せません。"));
        return;
    }
    State next = m_now;
    next.clips.removeAt(row);
    change(next);
}

void SongJoiner::set(int id, const QString &key, double value)
{
    const int row = rowOf(id);
    if (row < 0 || !std::isfinite(value))
        return;
    State next = m_now;
    SongJoin::Clip &clip = next.clips[row];
    if (key == QLatin1String("gap"))
        clip.gap = value;
    else if (key == QLatin1String("from"))
        clip.from = std::clamp(value, 0.0, clip.to - 0.05);
    else if (key == QLatin1String("to"))
        clip.to = std::clamp(value, clip.from + 0.05, m_songs[clip.song].length);
    else if (key == QLatin1String("gain"))
        clip.gain = std::clamp(value, -20.0, 20.0);
    else if (key == QLatin1String("fadeIn"))
        clip.fadeIn = std::clamp(value, 0.0, 30.0);
    else if (key == QLatin1String("fadeOut"))
        clip.fadeOut = std::clamp(value, 0.0, 30.0);
    change(next, key + QString::number(id));
}

void SongJoiner::setGaps(double seconds)
{
    State next = m_now;
    bool first = true;
    for (SongJoin::Clip &clip : next.clips) {
        if (clip.lane == 0 && !std::exchange(first, false))
            clip.gap = seconds;
    }
    change(next, text("gaps"));
}

void SongJoiner::setEven(bool on, double at)
{
    State next = m_now;
    next.even = on;
    next.evenAt = std::clamp(at, -30.0, -6.0);
    change(next, on == m_now.even ? text("even") : QString());
}

void SongJoiner::swap(int id, int by)
{
    State next = m_now;
    next.clips = SongJoin::swapped(next.clips, id, by);
    change(next);
}

void SongJoiner::move(int id, int lane, double at, double snap)
{
    State next = m_now;
    next.clips = SongJoin::moved(next.clips, id, lane, at, snap).clips;
    change(next);
}

QVariantMap SongJoiner::moving(int id, int lane, double at, double snap) const
{
    const SongJoin::Moved moved = SongJoin::moved(m_now.clips, id, lane, at, snap);
    return {{text("what"), moved.what}, {text("gap"), moved.gap}};
}

void SongJoiner::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo << m_now;
    m_now = m_undo.takeLast();
    m_lastWhat.clear();
    update();
}

void SongJoiner::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo << m_now;
    m_now = m_redo.takeLast();
    m_lastWhat.clear();
    update();
}

void SongJoiner::reset()
{
    change(m_first);
}

QVariantList SongJoiner::clips() const
{
    QVariantList list;
    const QList<SongJoin::Place> places = SongJoin::places(m_now.clips);
    QList<bool> begun(SongJoin::kLanes, false);
    for (int i = 0; i < m_now.clips.size(); ++i) {
        const SongJoin::Clip &clip = m_now.clips[i];
        const Song &song = m_songs[clip.song];
        const QString title = !song.info.title.isEmpty() && !(song.source.start > 0 || song.source.end > 0) ? song.info.title
            : !song.source.title.isEmpty() ? song.source.title : QFileInfo(song.source.path).completeBaseName();
        list << QVariantMap{{text("id"), clip.id}, {text("title"), title}, {text("lane"), clip.lane},
                            {text("first"), !std::exchange(begun[clip.lane], true)}, {text("gap"), clip.gap},
                            {text("at"), places[i].at}, {text("end"), places[i].end}, {text("from"), clip.from}, {text("to"), clip.to},
                            {text("length"), song.length}, {text("gain"), clip.gain}, {text("fadeIn"), clip.fadeIn}, {text("fadeOut"), clip.fadeOut}};
    }
    return list;
}

int SongJoiner::lanes() const
{
    int most = 0;
    for (const SongJoin::Clip &clip : m_now.clips)
        most = std::max(most, clip.lane + 1);
    return most;
}

std::pair<float, float> SongJoiner::span(int row, double from, double to) const
{
    if (row < 0 || row >= m_now.clips.size())
        return {0, 0};
    const auto &blocks = m_songs[m_now.clips[row].song].blocks;
    const qsizetype a = std::clamp<qsizetype>(qsizetype(from * kRate / kBlock), 0, blocks.size());
    const qsizetype b = std::clamp<qsizetype>(std::max(a + 1, qsizetype(std::ceil(to * kRate / kBlock))), 0, blocks.size());
    if (a >= b)
        return {0, 0};
    int low = 127;
    int high = -128;
    for (qsizetype i = a; i < b; ++i) {
        low = std::min<int>(low, blocks[i].first);
        high = std::max<int>(high, blocks[i].second);
    }
    return {low / 128.0f, high / 128.0f};
}

// ---- 音を作る

SongJoin::Render SongJoiner::render(const QList<SongJoin::Clip> &clips, double from, double to) const
{
    QList<SongJoin::Song> songs;
    for (const Song &song : m_songs)
        songs << SongJoin::Song{song.source.path, song.source.start, song.length, song.info.channels == 1};
    int rate = 0;
    bool mono = true;
    bool louder = false;
    for (const SongJoin::Clip &clip : clips) {
        rate = std::max(rate, m_songs[clip.song].info.rate);
        mono = mono && m_songs[clip.song].info.channels == 1;
        louder = louder || clip.gain > 0;
    }
    rate = std::clamp(rate, 8000, 192000);
    return SongJoin::render(clips, songs, rate, mono, louder || SongJoin::overlaps(clips), from, to);
}

void SongJoiner::withGains(int *task, const State &state, std::function<void(const QList<SongJoin::Clip> &)> then)
{
    if (!state.even) {
        then(state.clips);
        return;
    }
    for (const SongJoin::Clip &clip : state.clips) {
        const Song &song = m_songs[clip.song];
        if (song.loudness)
            continue;
        // 1 曲ずつ順に測る
        *task = m_pool.add(this, text("ffmpeg"), MediaInfo::loudnessArguments(song.source.path, song.source.start, song.source.end),
                           [this, task, state, then, index = clip.song](const TaskPool::Result &result) {
                               *task = 0;
                               const auto track = result.ok ? MediaInfo::parseLoudness(result.log) : std::nullopt;
                               m_songs[index].loudness = track.value_or(Loudness::Track{-200, -200, -1}); // 測れない曲は動かさない
                               withGains(task, state, then);
                           });
        return;
    }
    QList<SongJoin::Clip> clips = state.clips;
    const bool mono = std::all_of(clips.cbegin(), clips.cend(), [this](const SongJoin::Clip &c) { return m_songs[c.song].info.channels == 1; });
    for (SongJoin::Clip &clip : clips) {
        // 1 本の音を両側から出すと、測った時より 3 dB 大きくなる
        const double lufs = m_songs[clip.song].loudness->lufs + (!mono && m_songs[clip.song].info.channels == 1 ? 3.01 : 0);
        if (lufs > -70)
            clip.gain = std::clamp(clip.gain + state.evenAt - lufs, -40.0, 30.0);
    }
    then(clips);
}

void SongJoiner::stopPreparing()
{
    if (m_renderTask)
        m_pool.cancel(m_renderTask);
    m_renderTask = 0;
}

void SongJoiner::prepare(double at, bool next)
{
    if (!m_ready)
        return;
    stopPreparing();
    const double total = length();
    at = std::clamp(at, 0.0, total);
    // 最初は短くして、すぐ鳴らす。鳴らしている間に、続きを長めに作る
    const double end = std::min(total, at + (next ? 300 : 30));
    if (end - at < 0.01)
        return;
    withGains(&m_renderTask, m_now, [this, at, end, next](const QList<SongJoin::Clip> &clips) {
        const QString file = m_place->filePath(QStringLiteral("%1.flac").arg(++m_renders));
        const SongJoin::Render made = render(clips, at, end);
        m_renderTask = m_pool.add(this, text("ffmpeg"),
            quiet() + QStringList{text("-loglevel"), text("error"), text("-y")} + made.inputs
                + QStringList{text("-filter_complex"), made.graph, text("-map"), text("[out]"), text("-c:a"), text("flac"), text("-sample_fmt"), text("s16"),
                              text("-compression_level"), text("0"), text("file:") + file},
            [this, file, at, end, next](const TaskPool::Result &result) {
                m_renderTask = 0;
                if (!result.ok) {
                    QFile::remove(file);
                    emit failed(tr("つないだ音を作れませんでした。%1").arg(QString::fromUtf8(result.log).trimmed().section(QLatin1Char('\n'), -1)));
                    return;
                }
                m_rendered << file; // 鳴っているもの・次のもの・今のもの、の 3 つだけ残す
                while (m_rendered.size() > 3)
                    QFile::remove(m_rendered.takeFirst());
                emit prepared(file, at, end, next);
            });
    });
}

// ---- 書き出す

QVariantList SongJoiner::formats() const
{
    return Encoder::formats();
}

QString SongJoiner::formatFor(const QVariantMap &options) const
{
    if (const QString wanted = options.value(text("format")).toString(); !wanted.isEmpty())
        return EncodePlan::format(wanted).id;
    // 使う長さが一番長い形式
    QHash<QString, double> lengths;
    for (const SongJoin::Clip &clip : m_now.clips) {
        const QString codec = m_songs[clip.song].info.codec;
        QString id = text("flac");
        if (codec.startsWith(QLatin1String("pcm_")))
            id = text("wav");
        for (const EncodePlan::Format &format : EncodePlan::formats()) {
            if (format.id == codec)
                id = format.id;
        }
        lengths[id] += clip.length();
    }
    QString best = text("flac");
    for (const EncodePlan::Format &format : EncodePlan::formats()) {
        if (lengths.value(format.id) > lengths.value(best))
            best = format.id;
    }
    return best;
}

int SongJoiner::bitrateFor(const QVariantMap &options) const
{
    const EncodePlan::Format &format = EncodePlan::format(formatFor(options));
    if (format.lossless || m_now.clips.isEmpty())
        return 0;
    if (const int wanted = options.value(text("bitrate")).toInt(); wanted > 0)
        return wanted;
    double sum = 0;
    double length = 0;
    for (const SongJoin::Clip &clip : m_now.clips) {
        sum += EncodePlan::bitrateFor(m_songs[clip.song].info, format) * clip.length();
        length += clip.length();
    }
    MediaInfo average;
    average.codec = format.id;
    average.bitrate = int(std::lround(sum / length));
    return EncodePlan::bitrateFor(average, format);
}

double SongJoiner::originalSize() const
{
    double size = 0;
    for (const SongJoin::Clip &clip : m_now.clips) {
        const Song &song = m_songs[clip.song];
        const double whole = song.info.duration > 0 ? song.info.duration : song.length;
        size += double(QFileInfo(song.source.path).size()) * std::min(1.0, clip.length() / whole);
    }
    return size;
}

QUrl SongJoiner::suggested(const QVariantMap &options) const
{
    if (m_now.clips.isEmpty())
        return {};
    QDir dir = QFileInfo(m_songs[m_now.clips.first().song].source.path).dir();
    if (!QFileInfo(dir.absolutePath()).isWritable()) {
        dir = QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QStringLiteral("/lvxtn"));
        dir.mkpath(QStringLiteral("."));
    }
    const QString suffix = EncodePlan::format(formatFor(options)).suffix;
    const QString base = m_name.isEmpty() ? tr("つないだ曲") : QString(m_name).replace(QLatin1Char('/'), QLatin1Char('_'));
    QString path = dir.absoluteFilePath(base + QLatin1Char('.') + suffix);
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = dir.absoluteFilePath(QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(suffix));
    return QUrl::fromLocalFile(path);
}

MediaInfo SongJoiner::mixed(const QString &format) const
{
    MediaInfo info;
    info.codec = format;
    for (const SongJoin::Clip &clip : m_now.clips)
        info.bits = std::max(info.bits, m_songs[clip.song].info.bits);
    return info;
}

void SongJoiner::save(const QVariantMap &options, const QUrl &place)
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
            if (QFileInfo::exists(target)) {
                emit failed(tr("同じ名前のファイルがあります: %1").arg(target));
                return;
            }
        }
    }
    if (QFileInfo::exists(target)) {
        const QString real = QFileInfo(target).canonicalFilePath();
        for (const Song &song : std::as_const(m_songs)) {
            if (QFileInfo(song.source.path).canonicalFilePath() == real) {
                emit failed(tr("元の曲には上書きしません。別の名前にしてください。"));
                return;
            }
        }
    }
    if (!QFileInfo(QFileInfo(target).absolutePath()).isWritable()) {
        emit failed(tr("保存先に書き込めません: %1").arg(QFileInfo(target).absolutePath()));
        return;
    }
    // 曲名は並びの名前。歌手とアルバムは、全部同じ時だけ付ける
    QStringList artists;
    QStringList albums;
    for (const SongJoin::Clip &clip : std::as_const(m_now.clips)) {
        const Song &song = m_songs[clip.song];
        artists << (song.source.artist.isEmpty() ? song.info.artist : song.source.artist);
        albums << (song.source.album.isEmpty() ? song.info.album : song.source.album);
    }
    QStringList tags{text("-map_metadata"), text("-1"), text("-map_chapters"), text("-1"), text("-metadata"),
                     text("title=") + QFileInfo(target).completeBaseName()};
    if (artists.removeDuplicates(); artists.size() == 1 && !artists.first().isEmpty())
        tags << text("-metadata") << text("artist=") + artists.first();
    if (albums.removeDuplicates(); albums.size() == 1 && !albums.first().isEmpty())
        tags << text("-metadata") << text("album=") + albums.first();

    m_progress = 0;
    EncodePlan::Settings settings;
    settings.format = format;
    settings.bitrate = bitrate;
    const QStringList tail = tags + EncodePlan::encodeArguments(mixed(format), settings)
        + QStringList{text("-f"), EncodePlan::format(format).container};
    withGains(&m_saveTask, m_now, [this, tail, target, total = length()](const QList<SongJoin::Clip> &clips) {
        const SongJoin::Render made = render(clips);
        const QFileInfo file(target);
        m_partial = file.dir().absoluteFilePath(QLatin1Char('.') + file.fileName() + QStringLiteral(".part"));
        m_saveTask = m_pool.add(this, text("ffmpeg"),
            QStringList{text("-hide_banner"), text("-nostdin"), text("-loglevel"), text("error"), text("-y"), text("-progress"), text("pipe:1")}
                + made.inputs + QStringList{text("-filter_complex"), made.graph, text("-map"), text("[out]")} + tail
                + QStringList{text("file:") + m_partial},
            [this, target](const TaskPool::Result &result) {
                m_saveTask = 0;
                const QString reason = QString::fromUtf8(result.log).trimmed().section(QLatin1Char('\n'), -1);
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
            [this, total](const QByteArray &output) {
                if (const auto seconds = MediaInfo::parseProgress(output)) {
                    m_progress = std::clamp(*seconds / total, 0.0, 1.0);
                    emit savingChanged();
                }
            });
        emit savingChanged();
    });
    emit savingChanged();
}

void SongJoiner::stopSaving()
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
