#include "PlaylistModel.h"

#include "Cue.h"
#include "Encoder.h"
#include "MediaKind.h"
#include "Relocate.h"
#include "Remote.h"
#include "SongDetails.h"
#include "TaskPool.h"
#include "TrackCache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace {

constexpr double silence = -70; // これ以下は無音として扱う

QString freeName(const QDir &dir, const QString &name)
{
    QString path = dir.absoluteFilePath(name + QStringLiteral(".m3u8"));
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = dir.absoluteFilePath(QStringLiteral("%1 (%2).m3u8").arg(name).arg(i));
    return path;
}

bool isCue(const QString &path)
{
    return path.endsWith(QLatin1String(".cue"), Qt::CaseInsensitive);
}

bool writeText(const QString &path, const QString &text)
{
    QSaveFile out(path); // 途中で失敗しても、前の中身が残る
    return out.open(QIODevice::WriteOnly) && out.write(text.toUtf8()) >= 0 && out.commit();
}

} // namespace

PlaylistModel::PlaylistModel(const QString &home, TaskPool *pool, TrackCache *cache, QObject *parent)
    : QAbstractListModel(parent)
    , m_home(home)
    , m_pool(pool)
    , m_cache(cache)
    , m_encoder(new Encoder(this, pool))
{
    m_save.setSingleShot(true);
    m_save.setInterval(500);
    connect(&m_save, &QTimer::timeout, this, &PlaylistModel::saveNow);
}

PlaylistModel::~PlaylistModel()
{
    if (m_search) {
        m_search->requestInterruption();
        m_search->wait();
    }
    m_encoder->stop(); // 書きかけのファイルを残さない
    if (m_save.isActive())
        saveNow();
}

QString PlaylistModel::name() const
{
    return QFileInfo(m_file).completeBaseName();
}

QString PlaylistModel::Entry::range() const
{
    return M3u::Entry{{}, {}, 0, start, end, {}, {}, 0}.range();
}

QList<M3u::Entry> PlaylistModel::read(const QString &file, bool *ok, int *skipped)
{
    QFile in(file);
    const bool opened = in.open(QIODevice::ReadOnly);
    if (ok)
        *ok = opened;
    if (!opened)
        return {};
    const QFileInfo info(file);
    // .m3u も .cue も、UTF-8 とは限らない（日本のものは Shift_JIS が多い）
    const QString text = SongDetails::decode(in.readAll());
    return isCue(file) ? Cue::parse(text, info.absoluteFilePath()) : M3u::parse(text, info.absolutePath(), skipped);
}

PlaylistModel::Entry PlaylistModel::makeEntry(const M3u::Entry &row)
{
    Entry entry;
    entry.id = m_nextId++;
    entry.path = row.path;
    entry.title = row.title;
    entry.duration = row.duration;
    if (row.part()) {
        entry.start = row.start;
        entry.end = row.end;
        entry.artist = row.artist;
        entry.album = row.album;
        entry.track = row.track;
    }
    return entry;
}

QList<M3u::Entry> PlaylistModel::rows() const
{
    QList<M3u::Entry> rows;
    for (const Entry &entry : m_entries)
        rows.append({entry.path, titleOf(entry), entry.duration, entry.start, entry.end, entry.artist, entry.album,
                     entry.track});
    return rows;
}

bool PlaylistModel::load(const QString &file)
{
    bool opened = false;
    int skipped = 0;
    const QList<M3u::Entry> found = read(file, &opened, &skipped);
    if (!opened)
        return false;
    const QFileInfo info(file);

    beginResetModel();
    m_file = info.absoluteFilePath();
    m_entries.clear();
    for (const M3u::Entry &row : found) {
        m_entries << makeEntry(row);
    }
    endResetModel();
    setMessage(skipped ? tr("開けない場所の %n 曲は、読み飛ばしました。", nullptr, skipped) : QString());
    loadAlign();
    emit fileChanged();
    emit contentChanged();
    probe();
    if (m_align)
        measure();
    return true;
}

// ---- 今のプレイリスト

void PlaylistModel::keepOnly(const M3u::Entry &entry)
{
    if (count() == (entry.path.isEmpty() ? 0 : 1) && (m_entries.isEmpty() || m_entries[0].path + m_entries[0].range() == entry.key()))
        return;
    beginResetModel();
    m_entries.clear();
    m_currentId = 0;
    if (!entry.path.isEmpty()) {
        m_entries << makeEntry(entry);
        m_currentId = m_entries[0].id;
    }
    endResetModel();
    setMessage({});
    emit contentChanged();
    emit selectionChanged();
    emit currentChanged();
    probe();
}

bool PlaylistModel::keepAs(const QString &name)
{
    const QString plain = QString(name).replace(QLatin1Char('/'), QLatin1Char('_')).trimmed();
    if (plain.isEmpty() || m_entries.isEmpty())
        return false;
    const QString path = freeName(QDir(m_home), plain);
    if (!writeText(path, M3u::write(rows(), QFileInfo(path).absolutePath()))) {
        setMessage(tr("保存できませんでした: %1").arg(path));
        return false;
    }
    setMessage(tr("「%1」として残しました。").arg(QFileInfo(path).completeBaseName()));
    return true;
}

void PlaylistModel::settle(const QString &url, const QString &local)
{
    const auto bases = Remote::bases(url, local);
    bool changed = false;
    for (int row = 0; row < count(); ++row) {
        if (!Remote::mountable(m_entries[row].path))
            continue;
        const QString path = m_entries[row].path == url ? local : Remote::moved(m_entries[row].path, bases);
        if (path.isEmpty())
            continue;
        m_entries[row].path = path;
        touchRow(row);
        changed = true;
    }
    if (changed)
        probe();
}

void PlaylistModel::removeAt(int row)
{
    if (row < 0 || row >= count())
        return;
    beginRemoveRows({}, row, row);
    m_entries.removeAt(row);
    endRemoveRows();
    emit selectionChanged();
    edited();
    updateGains();
    emit currentChanged();
}

// ---- 並び

void PlaylistModel::add(const QList<QUrl> &urls)
{
    QStringList paths;
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
        else if (const QString address = QString::fromLatin1(url.toEncoded()); Remote::isAddress(address))
            paths << address;
    }
    addPaths(paths);
}

void PlaylistModel::addPaths(const QStringList &paths)
{
    QList<M3u::Entry> found;
    const QStringList files = Media::collectAudio(paths, true);
    for (const QString &path : files) {
        const MediaKind kind = Media::kindOfName(path);
        if (kind == MediaKind::Audio || kind == MediaKind::Video) {
            found.append({path, {}, 0});
        } else if (kind == MediaKind::Playlist) {
            found << read(path);
        }
    }
    addEntries(found);
}

void PlaylistModel::addEntries(const QList<M3u::Entry> &found)
{
    if (found.isEmpty()) {
        setMessage(tr("足せる曲や動画がありませんでした。"));
        return;
    }
    beginInsertRows({}, count(), count() + int(found.size()) - 1);
    for (const M3u::Entry &row : found) {
        m_entries << makeEntry(row);
    }
    endInsertRows();
    setMessage({});
    edited();
    probe();
    if (m_align)
        measure();
}

void PlaylistModel::removeSelected()
{
    const int row = focusRow();
    for (int i = count() - 1; i >= 0; --i) {
        if (!m_entries[i].selected)
            continue;
        beginRemoveRows({}, i, i);
        m_entries.removeAt(i);
        endRemoveRows();
    }
    emit selectionChanged();
    if (!m_entries.isEmpty() && row >= 0)
        select(std::min(row, count() - 1));
    edited();
    updateGains();
    emit currentChanged();
}

void PlaylistModel::moveSelected(int step)
{
    // 端に着いた曲で止め、選んだ曲どうしの順番は変えない
    bool moved = false;
    const auto swap = [&](int from, int to) {
        beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
        m_entries.move(from, to);
        endMoveRows();
        moved = true;
    };
    if (step < 0) {
        for (int i = 1; i < count(); ++i) {
            if (m_entries[i].selected && !m_entries[i - 1].selected)
                swap(i, i - 1);
        }
    } else {
        for (int i = count() - 2; i >= 0; --i) {
            if (m_entries[i].selected && !m_entries[i + 1].selected)
                swap(i, i + 1);
        }
    }
    if (moved) {
        edited();
        emit currentChanged();
    }
}

void PlaylistModel::moveTo(int row, int target)
{
    if (row < 0 || row >= count() || target < 0 || target >= count() || row == target)
        return;
    beginMoveRows({}, row, row, {}, target > row ? target + 1 : target);
    m_entries.move(row, target);
    endMoveRows();
    edited();
    emit currentChanged();
}

// ---- 選ぶ

void PlaylistModel::select(int row, int modifiers)
{
    if (row < 0 || row >= count())
        return;
    if (modifiers & Qt::ControlModifier) {
        m_entries[row].selected = !m_entries[row].selected;
        m_anchorId = m_entries[row].id;
    } else {
        const int anchor = rowOf(m_anchorId);
        const bool range = (modifiers & Qt::ShiftModifier) && anchor >= 0;
        const int from = range ? std::min(anchor, row) : row;
        const int to = range ? std::max(anchor, row) : row;
        for (int i = 0; i < count(); ++i)
            m_entries[i].selected = i >= from && i <= to;
        if (!range)
            m_anchorId = m_entries[row].id;
    }
    touchAll();
    emit selectionChanged();
}

int PlaylistModel::focusRow() const
{
    const int anchor = rowOf(m_anchorId);
    if (anchor >= 0 && m_entries[anchor].selected)
        return anchor;
    for (int i = 0; i < count(); ++i) {
        if (m_entries[i].selected)
            return i;
    }
    return -1;
}

void PlaylistModel::selectStep(int step)
{
    if (m_entries.isEmpty())
        return;
    const int row = focusRow();
    select(row < 0 ? std::max(0, current()) : std::clamp(row + step, 0, count() - 1));
}

void PlaylistModel::selectAll()
{
    for (Entry &entry : m_entries)
        entry.selected = true;
    touchAll();
    emit selectionChanged();
}

int PlaylistModel::selectDuplicates()
{
    // 同じファイルか、曲名・歌手・長さが同じもの。1 つ目は選ばない
    QSet<QString> seen;
    int found = 0;
    for (Entry &entry : m_entries) {
        const QString file = QFileInfo(entry.path).canonicalFilePath();
        QStringList keys{QLatin1Char('f') + (file.isEmpty() ? entry.path : file) + entry.range()};
        if (entry.info && !entry.info->title.isEmpty()) {
            keys << QStringLiteral("t%1\n%2\n%3")
                        .arg(entry.info->title.toLower(), entry.info->artist.toLower())
                        .arg(qRound(entry.info->duration));
        }
        entry.selected = std::any_of(keys.cbegin(), keys.cend(), [&](const QString &k) { return seen.contains(k); });
        found += entry.selected;
        for (const QString &key : std::as_const(keys))
            seen << key;
    }
    touchAll();
    emit selectionChanged();
    setMessage(found ? tr("重なっている %n 曲を選びました。", nullptr, found) : tr("重なっている曲はありません。"));
    return found;
}

// ---- 見つからない曲

int PlaylistModel::missingCount() const
{
    return int(std::count_if(m_entries.cbegin(), m_entries.cend(), [](const Entry &e) { return e.missing; }));
}

void PlaylistModel::findMissing(const QUrl &folder)
{
    if (m_search || !folder.isLocalFile())
        return;
    probe(); // 外したディスクをつなぎ直しただけなら、これで戻る
    QStringList lost;
    for (const Entry &entry : std::as_const(m_entries)) {
        if (entry.missing)
            lost << entry.path;
    }
    lost.removeDuplicates(); // 1 つのファイルを何曲にも分けている時
    if (lost.isEmpty()) {
        setMessage(tr("見つからない曲はありません。"));
        return;
    }
    // 大きなフォルダは時間がかかるので、画面とは別に探す
    const auto result = std::make_shared<Relocate::Result>();
    m_search = QThread::create([result, lost, root = folder.toLocalFile()] {
        const QStringList files =
            Relocate::scan(root, lost, [] { return QThread::currentThread()->isInterruptionRequested(); });
        *result = Relocate::match(lost, files);
    });
    m_search->setParent(this);
    connect(m_search, &QThread::finished, this, [this, result] {
        m_search->deleteLater();
        m_search = nullptr;
        emit searchingChanged();
        int found = 0;
        for (Entry &entry : m_entries) {
            // 探している間に戻ってきた曲は、そのままにする
            const QString path = entry.missing ? result->found.value(entry.path) : QString();
            entry.selected = !path.isEmpty();
            if (path.isEmpty())
                continue;
            entry.path = path;
            entry.missing = false;
            entry.expected = entry.part() ? 0 : entry.duration;
            entry.info.reset();
            entry.loudness.reset();
            entry.measureFailed = false;
            entry.note.clear();
            ++found;
        }
        touchAll();
        emit selectionChanged();
        QString text;
        if (found) {
            const QString before = m_file;
            edited();
            saveAlign(); // 「選んだ 1 曲に合わせる」の曲も動いたかもしれない
            if (m_file != before)
                text = m_message;
            probe();
            if (m_align)
                measure();
        }
        text = (found ? tr("%1 曲を見つけました。").arg(found) : tr("見つかりませんでした。")) + text;
        if (result->unsure)
            text += tr("%1 曲は、同じ名前のファイルがいくつかあって決められませんでした。").arg(result->unsure);
        setMessage(text);
    });
    setMessage({});
    emit searchingChanged();
    m_search->start();
}

// ---- 鳴らす

int PlaylistModel::current() const
{
    return rowOf(m_currentId);
}

void PlaylistModel::setCurrent(int row)
{
    const int before = current();
    m_currentId = row >= 0 && row < count() ? m_entries[row].id : 0;
    touchRow(before);
    touchRow(row);
    emit currentChanged();
}

int PlaylistModel::playableFrom(int row, int step) const
{
    for (int i = row; i >= 0 && i < count(); i += step < 0 ? -1 : 1) {
        if (Remote::there(m_entries[i].path))
            return i;
    }
    return -1;
}

double PlaylistModel::playbackGain(int row) const
{
    return m_align && row >= 0 && row < count() ? m_entries[row].gain : 0;
}

// ---- 曲を調べる

bool PlaylistModel::analyzing() const
{
    return std::any_of(m_entries.cbegin(), m_entries.cend(), [](const Entry &e) { return e.probing; });
}

void PlaylistModel::setInfo(Entry &entry, const MediaInfo &info)
{
    entry.info = info;
    if (entry.part()) {
        MediaInfo &own = *entry.info;
        own.title = entry.title;
        if (!entry.artist.isEmpty())
            own.artist = entry.artist;
        if (!entry.album.isEmpty())
            own.album = entry.album;
        own.track = entry.track > 0 ? QString::number(entry.track) : QString();
        own.duration = std::max(0.0, (entry.end > 0 ? std::min(entry.end, info.duration) : info.duration) - entry.start);
    }
    entry.duration = entry.info->duration;
    if (entry.expected > 0 && std::abs(entry.expected - info.duration) > 3)
        entry.note = tr("前の曲と長さが違います。別の曲かもしれません");
    entry.expected = 0;
}

void PlaylistModel::probe()
{
    for (int row = 0; row < count(); ++row) {
        Entry &entry = m_entries[row];
        if (entry.probing)
            continue;
        if (Remote::isAddress(entry.path))
            continue; // つなぐのは、再生する時だけ
        if (entry.missing == QFileInfo(entry.path).isFile()) {
            entry.missing = !entry.missing;
            touchRow(row);
        }
        if (entry.missing || entry.info)
            continue;
        if (const auto info = m_cache->info(entry.path)) {
            setInfo(entry, *info);
            touchRow(row);
            continue;
        }
        entry.probing = true;
        m_pool->add(this, QStringLiteral("ffprobe"), MediaInfo::probeArguments(entry.path),
                    [this, id = entry.id](const TaskPool::Result &result) {
                        const int at = rowOf(id);
                        if (result.missing)
                            setMessage(tr("ffprobe が見つかりません。FFmpeg を入れてください。"));
                        if (at >= 0) {
                            Entry &e = m_entries[at];
                            e.probing = false;
                            const auto info = MediaInfo::parseProbe(result.output);
                            if (info) {
                                m_cache->setInfo(e.path, *info);
                                setInfo(e, *info);
                            } else if (!result.missing) {
                                e.note = tr("この曲は読めません");
                            }
                            touchRow(at);
                        }
                        if (!analyzing()) {
                            m_cache->save();
                            updateGains(); // アルバムの名前がそろった
                            emit contentChanged();
                            emit analyzed();
                        }
                    });
    }
    emit contentChanged();
}

int PlaylistModel::unmeasured() const
{
    return int(std::count_if(m_entries.cbegin(), m_entries.cend(), [](const Entry &e) { return e.measuring; }));
}

void PlaylistModel::measure()
{
    for (int row = 0; row < count(); ++row) {
        Entry &entry = m_entries[row];
        if (entry.loudness || entry.measuring || entry.measureFailed || !QFileInfo(entry.path).isFile())
            continue;
        entry.loudness = m_cache->loudness(entry.path, entry.range());
        if (entry.loudness)
            continue;
        entry.measuring = true;
        m_pool->add(this, QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(entry.path, entry.start, entry.end),
                    [this, id = entry.id](const TaskPool::Result &result) {
                        const int at = rowOf(id);
                        if (result.missing)
                            setMessage(tr("ffmpeg が見つかりません。FFmpeg を入れてください。"));
                        if (at >= 0) {
                            Entry &e = m_entries[at];
                            e.measuring = false;
                            if (result.ok)
                                e.loudness = MediaInfo::parseLoudness(result.log);
                            if (e.loudness)
                                m_cache->setLoudness(e.path, *e.loudness, e.range());
                            else
                                e.measureFailed = true;
                        }
                        updateGains();
                        if (unmeasured() == 0) {
                            m_cache->save();
                            emit analyzed();
                        }
                    });
    }
    updateGains();
}

void PlaylistModel::updateGains()
{
    // 測り終わるまで動かさない。平均が 1 曲ごとに変わって、鳴っている音量が揺れるため
    QList<Loudness::Track> tracks;
    QHash<QString, int> albums;
    for (const Entry &entry : std::as_const(m_entries)) {
        Loudness::Track track = entry.loudness.value_or(Loudness::Track{-200, -200, -1});
        if (entry.info && !entry.info->album.isEmpty()) {
            const QString key = QFileInfo(entry.path).absolutePath() + QLatin1Char('\n') + entry.info->album;
            if (!albums.contains(key))
                albums.insert(key, int(albums.size()));
            track.album = albums.value(key);
        }
        tracks << track;
    }
    if (unmeasured() == 0) {
        Loudness::Options options;
        options.keepAlbums = m_keepAlbums;
        if (m_alignTo == QLatin1String("value"))
            options.target = m_alignValue;
        const int row = rowOf(m_trackId);
        if (m_alignTo == QLatin1String("track") && row >= 0 && tracks[row].lufs > silence)
            options.target = tracks[row].lufs;
        const Loudness::Plan plan = Loudness::plan(tracks, options);
        for (int i = 0; i < count(); ++i)
            m_entries[i].gain = plan.gains.value(i);
        m_target = plan.target;
        m_lowered = plan.lowered;
    }
    touchAll();
    emit gainsChanged();
}

void PlaylistModel::setAlign(bool on)
{
    if (m_align == on)
        return;
    m_align = on;
    saveAlign();
    emit alignChanged();
    if (on)
        measure();
    else
        emit gainsChanged();
}

void PlaylistModel::setAlignTo(const QString &mode)
{
    if (m_alignTo == mode)
        return;
    m_alignTo = mode;
    saveAlign();
    emit alignChanged();
    updateGains();
}

void PlaylistModel::setAlignValue(double lufs)
{
    const double value = std::clamp(lufs, -40.0, -5.0);
    if (m_alignValue == value)
        return;
    m_alignValue = value;
    saveAlign();
    emit alignChanged();
    updateGains();
}

void PlaylistModel::setKeepAlbums(bool keep)
{
    if (m_keepAlbums == keep)
        return;
    m_keepAlbums = keep;
    saveAlign();
    emit alignChanged();
    updateGains();
}

void PlaylistModel::alignToSelected()
{
    const int row = focusRow();
    if (row < 0) {
        setMessage(tr("合わせたい曲を、先に選んでください。"));
        return;
    }
    m_trackId = m_entries[row].id;
    m_alignTo = QStringLiteral("track");
    saveAlign();
    emit alignChanged();
    updateGains();
}

void PlaylistModel::loadAlign()
{
    const QVariantMap saved = QSettings().value(QStringLiteral("align/") + QString::fromLatin1(m_file.toUtf8().toHex()))
                                  .toMap();
    m_align = saved.value(QStringLiteral("on"), false).toBool();
    m_alignTo = saved.value(QStringLiteral("to"), QStringLiteral("average")).toString();
    m_alignValue = saved.value(QStringLiteral("value"), -16).toDouble();
    m_keepAlbums = saved.value(QStringLiteral("albums"), false).toBool();
    const QString track = saved.value(QStringLiteral("track")).toString();
    m_trackId = 0;
    for (const Entry &entry : std::as_const(m_entries)) {
        if (!track.isEmpty() && entry.path + entry.range() == track)
            m_trackId = entry.id;
    }
    emit alignChanged();
}

void PlaylistModel::saveAlign()
{
    if (m_loose)
        return;
    const int row = rowOf(m_trackId);
    QSettings().setValue(QStringLiteral("align/") + QString::fromLatin1(m_file.toUtf8().toHex()),
                         QVariantMap{{QStringLiteral("on"), m_align},
                                     {QStringLiteral("to"), m_alignTo},
                                     {QStringLiteral("value"), m_alignValue},
                                     {QStringLiteral("albums"), m_keepAlbums},
                                     {QStringLiteral("track"), row >= 0 ? m_entries[row].path + m_entries[row].range() : QString()}});
}

// ---- 保存

void PlaylistModel::edited()
{
    if (m_loose) {
        emit contentChanged();
        return;
    }
    if (QFileInfo(m_file).absolutePath() != QDir(m_home).absolutePath() || isCue(m_file)) {
        // よその場所のファイルは書き換えず、写しを作って、そちらを変える
        QDir().mkpath(m_home);
        const QString original = QFileInfo(m_file).fileName();
        m_file = freeName(QDir(m_home), name());
        saveNow();
        saveAlign();
        emit fileChanged();
        setMessage(tr("元の「%1」はそのままにして、写しを変えています。").arg(original));
    }
    m_save.start();
    emit contentChanged();
}

void PlaylistModel::flush()
{
    if (m_save.isActive())
        saveNow();
}

void PlaylistModel::saveNow()
{
    m_save.stop();
    if (!writeText(m_file, M3u::write(rows(), QFileInfo(m_file).absolutePath())))
        setMessage(tr("保存できませんでした: %1").arg(m_file));
}

bool PlaylistModel::exportTo(const QUrl &url)
{
    QString path = url.toLocalFile();
    if (path.isEmpty())
        return false;
    if (Media::kindOfName(path) != MediaKind::Playlist || isCue(path))
        path += QStringLiteral(".m3u8");
    const bool ok = writeText(path, M3u::write(rows(), QFileInfo(path).absolutePath()));
    setMessage(ok ? tr("書き出しました: %1").arg(path) : tr("書き出せませんでした: %1").arg(path));
    return ok;
}

bool PlaylistModel::rename(const QString &name)
{
    QString clean = name.simplified();
    clean.replace(QLatin1Char('/'), QChar(0xff0f));
    while (clean.startsWith(QLatin1Char('.')))
        clean.remove(0, 1);
    if (clean.isEmpty() || clean == this->name())
        return false;
    edited(); // よそのファイルなら、先に写しを作る
    saveNow();
    const QString next = QFileInfo(m_file).dir().absoluteFilePath(clean + QStringLiteral(".m3u8"));
    if (QFileInfo::exists(next) || !QFile::rename(m_file, next)) {
        setMessage(tr("「%1」という名前には変えられません。").arg(clean));
        return false;
    }
    m_file = next;
    saveAlign();
    setMessage({});
    emit fileChanged();
    return true;
}

// ---- 一覧として見せる

QString PlaylistModel::titleOf(const Entry &entry)
{
    if (entry.info && !entry.info->title.isEmpty())
        return entry.info->title;
    return entry.title.isEmpty() ? QFileInfo(Remote::name(entry.path)).completeBaseName() : entry.title;
}

double PlaylistModel::duration() const
{
    double total = 0;
    for (const Entry &entry : m_entries)
        total += entry.duration;
    return total;
}

int PlaylistModel::selectedCount() const
{
    return int(std::count_if(m_entries.cbegin(), m_entries.cend(), [](const Entry &e) { return e.selected; }));
}

int PlaylistModel::rowOf(int id) const
{
    for (int i = 0; id && i < count(); ++i) {
        if (m_entries[i].id == id)
            return i;
    }
    return -1;
}

void PlaylistModel::touchRow(int row)
{
    if (row >= 0 && row < count())
        emit dataChanged(index(row), index(row));
}

void PlaylistModel::touchAll()
{
    if (!m_entries.isEmpty())
        emit dataChanged(index(0), index(count() - 1));
}

void PlaylistModel::setJob(int id, Job job, double progress, const QString &note)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    m_entries[row].job = job;
    m_entries[row].progress = progress;
    m_entries[row].note = note;
    touchRow(row);
}

void PlaylistModel::setMessage(const QString &message)
{
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}

int PlaylistModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant PlaylistModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Entry &entry = m_entries[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
        return titleOf(entry);
    case ArtistRole:
        return entry.info ? entry.info->artist : QString();
    case PathRole:
        return entry.path;
    case DurationRole:
        return entry.duration;
    case MissingRole:
        return entry.missing;
    case SelectedRole:
        return entry.selected;
    case PlayingRole:
        return entry.id == m_currentId;
    case LufsRole: // 測っていなければ 0、無音は -70
        return entry.loudness ? std::max(silence, entry.loudness->lufs) : 0.0;
    case GainRole:
        return entry.gain;
    case JobRole:
        return int(entry.job);
    case ProgressRole:
        return entry.progress;
    case NoteRole:
        return entry.note;
    default:
        return {};
    }
}

QHash<int, QByteArray> PlaylistModel::roleNames() const
{
    return {{TitleRole, "title"},       {ArtistRole, "artist"},   {PathRole, "path"},
            {DurationRole, "duration"}, {MissingRole, "missing"}, {SelectedRole, "selected"},
            {PlayingRole, "playing"},   {LufsRole, "lufs"},       {GainRole, "gain"},
            {JobRole, "job"},           {ProgressRole, "progress"}, {NoteRole, "note"}};
}
