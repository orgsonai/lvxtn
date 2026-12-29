#include "Encoder.h"

#include "M3u.h"
#include "PlaylistModel.h"
#include "TaskPool.h"
#include "UpscalePlan.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

namespace {

QString localPath(const QString &text)
{
    return text.startsWith(QLatin1String("file:")) ? QUrl(text).toLocalFile() : text;
}

EncodePlan::Settings fromMap(const QVariantMap &map)
{
    EncodePlan::Settings s;
    s.format = map.value(QStringLiteral("format"), s.format).toString();
    s.bitrate = map.value(QStringLiteral("bitrate"), s.bitrate).toInt();
    s.sampleRate = map.value(QStringLiteral("sampleRate"), s.sampleRate).toInt();
    s.bits = map.value(QStringLiteral("bits"), s.bits).toInt();
    s.directory = localPath(map.value(QStringLiteral("directory")).toString());
    s.nameTemplate = map.value(QStringLiteral("nameTemplate"), s.nameTemplate).toString();
    const QString level = map.value(QStringLiteral("level")).toString();
    s.level = level == QLatin1String("keep") ? EncodePlan::Level::Keep
        : level == QLatin1String("target")   ? EncodePlan::Level::Target
        : level == QLatin1String("shift")    ? EncodePlan::Level::Shift
                                             : EncodePlan::Level::List;
    s.levelAt = map.value(QStringLiteral("levelAt"), s.levelAt).toDouble();
    s.levelBy = map.value(QStringLiteral("levelBy"), s.levelBy).toDouble();
    s.copyUnchanged = map.value(QStringLiteral("copyUnchanged"), s.copyUnchanged).toBool();
    const QString movies = map.value(QStringLiteral("movies")).toString();
    s.movies = movies == QLatin1String("convert") ? EncodePlan::Movies::Convert
        : movies == QLatin1String("skip")         ? EncodePlan::Movies::Skip
                                                  : EncodePlan::Movies::Audio;
    s.movieContainer = map.value(QStringLiteral("movieContainer"), s.movieContainer).toString();
    s.movieCodec = map.value(QStringLiteral("movieCodec"), s.movieCodec).toString();
    s.movieQuality = map.value(QStringLiteral("movieQuality"), s.movieQuality).toInt();
    s.movieHeight = map.value(QStringLiteral("movieHeight"), s.movieHeight).toInt();
    if (const QString redraw = map.value(QStringLiteral("movieRedraw")).toString(); !redraw.isEmpty())
        s.movieShader = UpscalePlan::bundle(redraw);
    s.movieGpu = map.value(QStringLiteral("movieGpu"), s.movieGpu).toBool();
    const QString existing = map.value(QStringLiteral("existing")).toString();
    s.existing = existing == QLatin1String("skip") ? EncodePlan::Existing::Skip
        : existing == QLatin1String("overwrite")   ? EncodePlan::Existing::Overwrite
                                                   : EncodePlan::Existing::Rename;
    return s;
}

// 前の版は「動画は音だけ取り出す」の入り切りだけだった。今の項目に読み替える
QVariantMap upgraded(QVariantMap map)
{
    const QVariant old = map.take(QStringLiteral("takeAudioFromVideo"));
    if (old.isValid() && !map.contains(QStringLiteral("movies")))
        map.insert(QStringLiteral("movies"), old.toBool() ? QStringLiteral("audio") : QStringLiteral("skip"));
    // 音量も「揃えた音量で書き込む」の入り切りだけだった
    const QVariant gain = map.take(QStringLiteral("applyGain"));
    if (gain.isValid() && !map.contains(QStringLiteral("level")))
        map.insert(QStringLiteral("level"), gain.toBool() ? QStringLiteral("list") : QStringLiteral("keep"));
    return map;
}

} // namespace

Encoder::Encoder(PlaylistModel *playlist, TaskPool *pool)
    : QObject(playlist)
    , m_playlist(playlist)
    , m_pool(pool)
{
    m_moviePool.setLimit(1);
}

QVariantList Encoder::containers() const
{
    QVariantList list;
    for (const EncodePlan::Container &c : EncodePlan::containers())
        list << QVariantMap{{QStringLiteral("id"), c.id}, {QStringLiteral("label"), c.label}, {QStringLiteral("codecs"), c.codecs}};
    return list;
}

void Encoder::checkGpu()
{
    if (std::exchange(m_gpuChecked, true))
        return;
    m_pool->add(this, QStringLiteral("ffmpeg"),
                QStringLiteral("-v error -nostdin -f lavfi -i color=s=64x64:d=0.1 -vf libplacebo=w=128:h=128 -f null -").split(QLatin1Char(' ')),
                [this](const TaskPool::Result &result) {
                    if (!result.ok)
                        return;
                    m_canRedraw = true;
                    emit gpuCodecsChanged();
                });
    // ffmpeg が形式を知っていても、GPU が無かったり古かったりすると作れない。小さな絵で本当に試す
    for (const char *codec : {"h264", "hevc", "av1"}) {
        const QString name = QString::fromLatin1(codec);
        m_pool->add(this, QStringLiteral("ffmpeg"),
                    QStringLiteral("-v error -nostdin -f lavfi -i color=s=320x240:d=0.2 -c:v %1_nvenc -f null -")
                        .arg(name).split(QLatin1Char(' ')),
                    [this, name](const TaskPool::Result &result) {
                        if (!result.ok)
                            return;
                        m_gpuCodecs << name;
                        emit gpuCodecsChanged();
                    });
    }
}

QVariantList Encoder::formats()
{
    QVariantList list;
    for (const EncodePlan::Format &f : EncodePlan::formats()) {
        QVariantList bitrates;
        for (int rate : f.bitrates)
            bitrates << rate;
        list << QVariantMap{{QStringLiteral("id"), f.id},
                            {QStringLiteral("label"), f.label},
                            {QStringLiteral("lossless"), f.lossless},
                            {QStringLiteral("bitrates"), bitrates},
                            {QStringLiteral("defaultBitrate"), f.defaultBitrate}};
    }
    return list;
}

QVariantMap Encoder::settings() const
{
    const EncodePlan::Settings d;
    QVariantMap map{{QStringLiteral("format"), d.format},
                    {QStringLiteral("bitrate"), d.bitrate},
                    {QStringLiteral("sampleRate"), d.sampleRate},
                    {QStringLiteral("bits"), d.bits},
                    {QStringLiteral("directory"),
                     QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QStringLiteral("/lvxtn")},
                    {QStringLiteral("nameTemplate"), d.nameTemplate},
                    {QStringLiteral("level"), QStringLiteral("list")},
                    {QStringLiteral("levelAt"), d.levelAt},
                    {QStringLiteral("levelBy"), d.levelBy},
                    {QStringLiteral("copyUnchanged"), d.copyUnchanged},
                    {QStringLiteral("movies"), QStringLiteral("audio")},
                    {QStringLiteral("movieContainer"), d.movieContainer},
                    {QStringLiteral("movieCodec"), d.movieCodec},
                    {QStringLiteral("movieQuality"), d.movieQuality},
                    {QStringLiteral("movieHeight"), d.movieHeight},
                    {QStringLiteral("movieRedraw"), QString()},
                    {QStringLiteral("movieGpu"), d.movieGpu},
                    {QStringLiteral("existing"), QStringLiteral("rename")},
                    {QStringLiteral("makePlaylist"), true}};
    map.insert(upgraded(QSettings().value(QStringLiteral("encode")).toMap()));
    map.insert(QStringLiteral("onlySelected"), false); // これだけは毎回選ぶ
    return map;
}

QStringList Encoder::presets() const
{
    return QSettings().value(QStringLiteral("encodePresets")).toMap().keys();
}

QVariantMap Encoder::preset(const QString &name) const
{
    QVariantMap map = settings(); // 後の版で増えた項目は、今の値のままにする
    map.insert(upgraded(QSettings().value(QStringLiteral("encodePresets")).toMap().value(name).toMap()));
    return map;
}

QString Encoder::presetOf(const QVariantMap &settings) const
{
    const QVariantMap all = QSettings().value(QStringLiteral("encodePresets")).toMap();
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        const QVariantMap saved = upgraded(it.value().toMap());
        bool same = true;
        for (auto row = saved.cbegin(); row != saved.cend(); ++row)
            same = same && settings.value(row.key()) == row.value();
        if (same)
            return it.key();
    }
    return {};
}

void Encoder::savePreset(const QString &name, const QVariantMap &settings)
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        return;
    QVariantMap kept = settings;
    kept.remove(QStringLiteral("onlySelected")); // これだけは毎回選ぶ
    QVariantMap all = QSettings().value(QStringLiteral("encodePresets")).toMap();
    all.insert(clean, kept);
    QSettings().setValue(QStringLiteral("encodePresets"), all);
    emit presetsChanged();
}

void Encoder::removePreset(const QString &name)
{
    QVariantMap all = QSettings().value(QStringLiteral("encodePresets")).toMap();
    all.remove(name);
    QSettings().setValue(QStringLiteral("encodePresets"), all);
    emit presetsChanged();
}

EncodePlan::Plan Encoder::plan(const QVariantMap &settings, QList<int> *entries) const
{
    const bool onlySelected = settings.value(QStringLiteral("onlySelected")).toBool();
    QList<EncodePlan::Source> sources;
    for (const PlaylistModel::Entry &entry : m_playlist->entries()) {
        if (onlySelected && !entry.selected)
            continue;
        sources.append({entry.path, entry.missing ? MediaInfo() : entry.info.value_or(MediaInfo()),
                        m_playlist->align() ? entry.gain : 0, entry.start, entry.end, entry.loudness});
        if (entries)
            *entries << entry.id;
    }
    return EncodePlan::make(sources, fromMap(settings));
}

QVariantMap Encoder::preview(const QVariantMap &settings) const
{
    const EncodePlan::Plan p = plan(settings);
    return {{QStringLiteral("jobs"), int(p.jobs.size())},
            {QStringLiteral("existing"), p.existing},
            {QStringLiteral("skipped"), p.skipped},
            {QStringLiteral("lossyAgain"), p.lossyAgain},
            {QStringLiteral("movies"), p.movies},
            {QStringLiteral("lostSubtitles"), p.lostSubtitles},
            {QStringLiteral("example"),
             p.jobs.isEmpty() ? QString() : QFileInfo(p.jobs.first().output).fileName()}};
}

void Encoder::start(const QVariantMap &settings)
{
    if (running() || m_playlist->analyzing())
        return;
    const EncodePlan::Settings wanted = fromMap(settings);
    if (wanted.movieShader.isEmpty() && !settings.value(QStringLiteral("movieRedraw")).toString().isEmpty()) {
        m_message = tr("AI の部品を一時置き場へ出せませんでした。");
        emit changed();
        return; // 描き直していないものを、黙って作らない
    }
    const bool gains = wanted.level == EncodePlan::Level::Target || (wanted.level == EncodePlan::Level::List && m_playlist->align());
    if (gains)
        m_playlist->measure();
    if (gains && m_playlist->unmeasured() > 0)
        return; // 測り終わる前に始めると、揃わないまま書き込んでしまう

    m_directory = wanted.directory;
    if (m_directory.isEmpty() || !QDir().mkpath(m_directory) || !QFileInfo(m_directory).isWritable()) {
        m_message = tr("保存先に書き込めません: %1").arg(m_directory);
        emit changed();
        return;
    }
    QSettings().setValue(QStringLiteral("encode"), settings);

    for (const Item &item : std::as_const(m_jobs))
        m_playlist->setJob(item.entry, PlaylistModel::NoJob);
    m_jobs.clear();
    m_playlistFile.clear();
    m_message.clear();
    m_existing = wanted.existing;
    m_makePlaylist = settings.value(QStringLiteral("makePlaylist"), true).toBool();

    QList<int> entries;
    const EncodePlan::Plan p = plan(settings, &entries);
    for (const EncodePlan::Job &job : p.jobs) {
        Item item;
        item.job = job;
        item.entry = entries.at(job.row);
        for (const PlaylistModel::Entry &entry : m_playlist->entries()) {
            if (entry.id == item.entry && entry.info)
                item.title = entry.info->title;
        }
        m_jobs << item;
    }
    if (m_jobs.isEmpty())
        m_message = tr("変換する曲がありません。");
    for (int i = 0; i < total(); ++i)
        launch(i);
    emit changed();
    emit progressChanged();
}

void Encoder::launch(int index)
{
    Item &item = m_jobs[index];
    item.state = Waiting;
    item.progress = 0;
    m_playlist->setJob(item.entry, PlaylistModel::Waiting);

    const bool copy = item.job.arguments.isEmpty();
    const QString program = copy ? QStringLiteral("cp") : QStringLiteral("ffmpeg");
    const QStringList arguments =
        copy ? QStringList{QStringLiteral("--"), item.job.source, item.job.partial} : item.job.arguments;
    const int task = poolOf(index).add(
        this, program, arguments,
        [this, index](const TaskPool::Result &result) {
            const QString log = QString::fromUtf8(result.log).trimmed().section(QLatin1Char('\n'), -1);
            if (result.missing)
                finish(index, false, tr("ffmpeg が見つかりません"));
            else
                finish(index, result.ok, log);
        },
        [this, index](const QByteArray &output) {
            Item &running = m_jobs[index];
            const auto seconds = MediaInfo::parseProgress(output);
            if (!seconds)
                return;
            running.progress = running.job.duration > 0 ? std::clamp(*seconds / running.job.duration, 0.0, 1.0) : 0;
            m_playlist->setJob(running.entry, PlaylistModel::Running, running.progress);
            emit progressChanged();
        });
    m_tasks.insert(index, task);
}

void Encoder::finish(int index, bool ok, const QString &log)
{
    m_tasks.remove(index);
    Item &item = m_jobs[index];
    QString note = log;
    if (ok && QFileInfo(item.job.partial).size() == 0) {
        ok = false;
        note = tr("書き出した中身が空でした");
    }
    if (ok) {
        if (m_existing == EncodePlan::Existing::Overwrite) {
            ok = std::rename(QFile::encodeName(item.job.partial).constData(),
                             QFile::encodeName(item.job.output).constData()) == 0;
            if (!ok)
                note = tr("正しい名前に変えられませんでした");
        } else {
            // 変換している間に同じ名前ができていたら、消さずに失敗にする
            ok = QFile::rename(item.job.partial, item.job.output);
            if (!ok)
                note = tr("保存先に同じ名前のファイルがあります");
        }
    } else if (note.isEmpty()) {
        note = tr("変換できませんでした");
    }
    if (!ok)
        QFile::remove(item.job.partial);
    item.state = ok ? Done : Failed;
    item.progress = ok ? 1 : 0;
    m_playlist->setJob(item.entry, ok ? PlaylistModel::Done : PlaylistModel::Failed, item.progress, note);
    if (!running())
        finishAll();
    emit changed();
    emit progressChanged();
}

void Encoder::finishAll()
{
    m_message = failed() ? tr("%1 曲を変換し、%2 曲は失敗しました。").arg(finished()).arg(failed())
                         : tr("%1 曲を変換しました。").arg(finished());
    if (!m_makePlaylist || finished() == 0)
        return;
    QList<M3u::Entry> rows;
    for (const Item &item : std::as_const(m_jobs)) {
        if (item.state == Done)
            rows.append({item.job.output, item.title, item.job.duration});
    }
    if (m_playlistFile.isEmpty()) {
        const QDir dir(m_directory);
        const QString name = m_playlist->name().isEmpty() ? tr("プレイリスト") : m_playlist->name(); // 「今のプレイリスト」には名前が無い
        m_playlistFile = dir.absoluteFilePath(name + QStringLiteral(".m3u8"));
        for (int i = 2; QFileInfo::exists(m_playlistFile); ++i)
            m_playlistFile = dir.absoluteFilePath(QStringLiteral("%1 (%2).m3u8").arg(name).arg(i));
    }
    QSaveFile out(m_playlistFile);
    if (!out.open(QIODevice::WriteOnly) || out.write(M3u::write(rows, m_directory).toUtf8()) < 0 || !out.commit())
        m_message += tr("プレイリストは作れませんでした。");
}

void Encoder::stop()
{
    const QHash<int, int> tasks = std::exchange(m_tasks, {});
    // 後ろから止める。前から止めると、待っていた曲が始まってしまう
    QList<int> order = tasks.keys();
    std::sort(order.begin(), order.end(), std::greater<>());
    for (int index : std::as_const(order)) {
        poolOf(index).cancel(tasks.value(index));
        Item &item = m_jobs[index];
        QFile::remove(item.job.partial);
        item.state = Stopped;
        item.progress = 0;
        m_playlist->setJob(item.entry, PlaylistModel::Stopped);
    }
    if (!order.isEmpty())
        m_message = tr("止めました。%1 曲は終わっています。").arg(finished());
    emit changed();
    emit progressChanged();
}

void Encoder::resume()
{
    if (running())
        return;
    m_message.clear();
    for (int i = 0; i < total(); ++i) {
        if (m_jobs[i].state != Done)
            launch(i);
    }
    emit changed();
    emit progressChanged();
}

int Encoder::count(State state) const
{
    return int(std::count_if(m_jobs.cbegin(), m_jobs.cend(), [state](const Item &i) { return i.state == state; }));
}

double Encoder::progress() const
{
    // 長い曲ほど重く数える
    double all = 0;
    double done = 0;
    for (const Item &item : m_jobs) {
        const double weight = std::max(1.0, item.job.duration);
        all += weight;
        done += weight * item.progress;
    }
    return all > 0 ? done / all : 0;
}
