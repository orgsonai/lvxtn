#include "SongLibrary.h"

#include "MediaInfo.h"
#include "MediaKind.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>

#include <algorithm>
#include <memory>
#include <utility>

namespace {

constexpr int kMostFound = 500; // 言葉で探した時に出す曲の数

int firstNumber(const QString &text) // "3/9" なら 3
{
    return text.section(QLatin1Char('/'), 0, 0).trimmed().toInt();
}

QString nameOf(const SongLibrary::Song &song)
{
    return song.title.isEmpty() ? QFileInfo(song.path).completeBaseName() : song.title;
}

const QString &artistOf(const SongLibrary::Song &song)
{
    return song.albumArtist.isEmpty() ? song.artist : song.albumArtist;
}

// 名前の順。数字は大きさで比べる
struct ByName {
    QCollator collator;
    ByName()
    {
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
    }
    // 名前の無いものは最後
    int operator()(const QString &a, const QString &b) const
    {
        if (a.isEmpty() || b.isEmpty())
            return int(a.isEmpty()) - int(b.isEmpty());
        return collator.compare(a, b);
    }
};

} // namespace

QString SongLibrary::plain(const QString &text)
{
    QString result = text.normalized(QString::NormalizationForm_KC).toCaseFolded();
    for (QChar &c : result) {
        if (c >= QChar(0x30a1) && c <= QChar(0x30f6))
            c = QChar(c.unicode() - 0x60);
    }
    return result;
}

QString SongLibrary::albumPlace(const Song &song)
{
    if (song.album.isEmpty())
        return {};
    if (!song.albumArtist.isEmpty())
        return song.album + QLatin1Char('\n') + song.albumArtist;
    // 代表の名前が無ければ、同じフォルダのものを 1 枚とみなす。「CD 2」のような枚数分けのフォルダは 1 つ上で見る
    static const QRegularExpression part(QStringLiteral(R"(^(cd|disc|disk|ディスク)[\s_-]*\d+$)"),
                                         QRegularExpression::CaseInsensitiveOption);
    QString folder = song.path.section(QLatin1Char('/'), 0, -2);
    if (part.match(folder.section(QLatin1Char('/'), -1).normalized(QString::NormalizationForm_KC)).hasMatch())
        folder = folder.section(QLatin1Char('/'), 0, -2);
    return song.album + QLatin1Char('\n') + folder;
}

QList<SongLibrary::Row> SongLibrary::rows(const QList<Song> &songs, const QString &by, const QString &inside,
                                          const QString &words)
{
    static const ByName compare;
    const auto songRow = [](const Song &song, bool withArtist) {
        return Row{QStringLiteral("song"), nameOf(song), withArtist ? song.artist : QString(), 0, song.path, {}};
    };
    const auto inAlbum = [](const Song *a, const Song *b) {
        if (a->disc != b->disc)
            return a->disc < b->disc;
        if (a->track != b->track)
            return a->track < b->track;
        return compare(QFileInfo(a->path).fileName(), QFileInfo(b->path).fileName()) < 0;
    };
    struct Album {
        QString name;
        QString artist; // 何人もいれば空
        QList<const Song *> songs;
    };
    const auto albumsOf = [&](const QList<const Song *> &some) {
        QHash<QString, Album> found;
        for (const Song *song : some) {
            Album &album = found[albumPlace(*song)];
            if (album.songs.isEmpty()) {
                album.name = song->album;
                album.artist = artistOf(*song);
            } else if (album.artist != artistOf(*song)) {
                album.artist.clear();
            }
            album.songs << song;
        }
        QList<Album> list = found.values();
        for (Album &album : list)
            std::sort(album.songs.begin(), album.songs.end(), inAlbum);
        std::sort(list.begin(), list.end(), [](const Album &a, const Album &b) {
            const int order = compare(a.name, b.name);
            return order ? order < 0 : a.songs.first()->path < b.songs.first()->path;
        });
        return list;
    };
    const auto headed = [&](const QList<const Song *> &some) {
        QList<Row> rows;
        for (const Album &album : albumsOf(some)) {
            rows << Row{QStringLiteral("heading"), album.name.isEmpty() ? tr("アルバム名なし") : album.name, album.artist,
                        int(album.songs.size()), {}, {}};
            for (const Song *song : album.songs)
                rows << songRow(*song, album.artist.isEmpty() || song->artist != album.artist);
        }
        return rows;
    };

    QList<const Song *> some;
    const QStringList wanted = plain(words).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (!wanted.isEmpty()) {
        for (const Song &song : songs) {
            const QString all = plain(QStringList{nameOf(song), song.artist, song.albumArtist, song.album}.join(QLatin1Char('\n')));
            if (std::all_of(wanted.cbegin(), wanted.cend(), [&](const QString &word) { return all.contains(word); }))
                some << &song;
            if (some.size() >= kMostFound)
                break;
        }
        return headed(some);
    }

    if (!inside.isNull()) {
        for (const Song &song : songs) {
            const bool here = by == QLatin1String("album") ? albumPlace(song) == inside
                                                          : plain(artistOf(song)) == inside;
            if (here)
                some << &song;
        }
        QList<Row> found = headed(some);
        for (Row &row : found) {
            if (by == QLatin1String("artist") && row.kind == QLatin1String("heading"))
                row.sub.clear(); // 上に出ている名前の繰り返しになる
        }
        return found;
    }

    QList<Row> rows;
    if (by == QLatin1String("album")) {
        for (const Song &song : songs)
            some << &song;
        for (const Album &album : albumsOf(some)) {
            rows << Row{QStringLiteral("album"), album.name.isEmpty() ? tr("アルバム名なし") : album.name, album.artist,
                        int(album.songs.size()), {}, albumPlace(*album.songs.first())};
        }
        return rows;
    }
    QHash<QString, Row> artists;
    for (const Song &song : songs) {
        const QString place = plain(artistOf(song)); // 「ABBA」と「Abba」は同じ人
        Row &row = artists[place];
        if (row.count++ == 0) {
            const QString name = artistOf(song);
            row = Row{QStringLiteral("artist"), name.isEmpty() ? tr("アーティスト名なし") : name, {}, 1, {}, place};
        }
    }
    rows = artists.values();
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        const int order = a.place.isEmpty() || b.place.isEmpty() ? compare(a.place, b.place) : compare(a.text, b.text);
        return order ? order < 0 : a.place < b.place;
    });
    return rows;
}

SongLibrary::Song SongLibrary::readTags(Song song, const QByteArray &json)
{
    song.read = true;
    const auto info = MediaInfo::parseProbe(json);
    if (!info)
        return song; // 壊れたファイル。名前だけで並べる
    song.title = info->title;
    song.artist = info->artist;
    song.albumArtist = info->albumArtist;
    song.album = info->album;
    song.track = firstNumber(info->track);
    song.disc = firstNumber(info->disc);
    return song;
}

// ---- 覚えておく・探す

SongLibrary::SongLibrary(const QString &file, QObject *parent)
    : QAbstractListModel(parent)
    , m_file(file)
{
    m_pool.setLimit(std::clamp(QThread::idealThreadCount() / 2, 1, 4)); // 聴いている間も裏で読むので、控えめに
    m_later.setSingleShot(true);
    m_later.setInterval(700);
    connect(&m_later, &QTimer::timeout, this, [this] {
        show();
        emit songsChanged();
    });

    QFile in(m_file);
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(in.readAll()).object();
    for (const QJsonValue &folder : root.value(QLatin1String("folders")).toArray())
        m_folders << folder.toString();
    for (const QJsonValue &value : root.value(QLatin1String("songs")).toArray()) {
        const QJsonArray a = value.toArray();
        if (a.size() < 8)
            continue;
        m_songs << Song{a[0].toString(), a[1].toString(), a[2].toString(), a[3].toString(), a[4].toString(),
                        a[5].toString(), a[6].toInt(), a[7].toInt(), true};
    }
    show();
}

SongLibrary::~SongLibrary()
{
    if (m_scan) {
        m_scan->disconnect(this);
        m_scan->requestInterruption();
        m_scan->wait();
        delete m_scan;
    }
    if (m_left > 0)
        save(); // 途中まで読んだ分も残す
}

void SongLibrary::save()
{
    QJsonArray songs;
    for (const Song &song : std::as_const(m_songs)) {
        if (song.read)
            songs << QJsonArray{song.path, song.stamp, song.title, song.artist, song.albumArtist, song.album, song.disc, song.track};
    }
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (!out.open(QIODevice::WriteOnly))
        return;
    out.write(QJsonDocument(QJsonObject{{QLatin1String("folders"), QJsonArray::fromStringList(m_folders)},
                                        {QLatin1String("songs"), songs}}).toJson(QJsonDocument::Compact));
    out.commit();
}

void SongLibrary::addFolder(const QUrl &folder)
{
    const QString path = QDir::cleanPath(folder.toLocalFile());
    if (path.isEmpty() || !QFileInfo(path).isDir() || m_folders.contains(path))
        return;
    m_folders << path;
    m_started = true;
    save();
    emit foldersChanged();
    refresh();
}

void SongLibrary::removeFolder(const QString &folder)
{
    if (!m_folders.removeOne(folder))
        return;
    m_songs.removeIf([this](const Song &song) {
        return std::none_of(m_folders.cbegin(), m_folders.cend(),
                            [&](const QString &kept) { return song.path.startsWith(kept + QLatin1Char('/')); });
    });
    leave();
    save();
    show();
    emit foldersChanged();
    emit songsChanged();
}

void SongLibrary::start()
{
    if (!std::exchange(m_started, true))
        refresh();
}

void SongLibrary::refresh()
{
    if (m_scan) {
        m_again = true;
        return;
    }
    if (m_folders.isEmpty())
        return;
    const auto files = std::make_shared<QHash<QString, QString>>();
    const auto looked = std::make_shared<QStringList>();
    m_scan = QThread::create([files, looked, folders = m_folders] {
        for (const QString &folder : folders) {
            const QDir dir(folder);
            // 外したディスク。覚えた曲を消さないように、見なかったことにする
            if (!dir.exists() || dir.isEmpty())
                continue;
            QDirIterator it(folder, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (QThread::currentThread()->isInterruptionRequested())
                    return;
                const QFileInfo info = it.nextFileInfo();
                if (Media::kindOfPath(info.filePath()) == MediaKind::Audio) {
                    files->insert(info.filePath(), QStringLiteral("%1-%2").arg(info.size())
                                                       .arg(info.lastModified().toMSecsSinceEpoch()));
                }
            }
            *looked << folder;
        }
    });
    connect(m_scan, &QThread::finished, this, [this, files, looked] {
        std::exchange(m_scan, nullptr)->deleteLater();
        found(*files, *looked);
        if (std::exchange(m_again, false))
            refresh();
    });
    m_scan->start(QThread::LowPriority);
    emit songsChanged();
}

void SongLibrary::found(const QHash<QString, QString> &files, const QStringList &looked)
{
    const auto under = [](const QString &path, const QStringList &folders) {
        return std::any_of(folders.cbegin(), folders.cend(),
                           [&](const QString &folder) { return path.startsWith(folder + QLatin1Char('/')); });
    };
    QHash<QString, QString> fresh = files;
    QList<Song> songs;
    for (const Song &song : std::as_const(m_songs)) {
        const auto same = fresh.constFind(song.path);
        if (same == fresh.constEnd()) {
            if (!under(song.path, looked) && under(song.path, m_folders))
                songs << song; // 今は見えない場所のもの
        } else if (*same == song.stamp) {
            songs << song;
            fresh.erase(same);
        }
    }
    for (auto it = fresh.cbegin(); it != fresh.cend(); ++it) {
        if (under(it.key(), m_folders)) // 探している間に外したフォルダもある
            songs << Song{it.key(), it.value(), {}, {}, {}, {}, 0, 0, false};
    }
    std::sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return a.path < b.path; });
    m_songs = songs;
    readNext();
}

void SongLibrary::readNext()
{
    // 前に頼んだ分が残っていても、同じ曲を 2 度は頼まない
    m_left = 0;
    for (const Song &song : std::as_const(m_songs)) {
        if (song.read)
            continue;
        ++m_left;
        if (m_asked.contains(song.path))
            continue;
        m_asked << song.path;
        m_pool.add(this, QStringLiteral("ffprobe"), MediaInfo::probeArguments(song.path),
                   [this, path = song.path](const TaskPool::Result &result) {
                       m_asked.remove(path);
                       const auto at = std::lower_bound(m_songs.begin(), m_songs.end(), path,
                                                        [](const Song &one, const QString &p) { return one.path < p; });
                       if (at != m_songs.end() && at->path == path && !at->read) {
                           *at = readTags(*at, result.output);
                           --m_left;
                       }
                       if (m_left == 0)
                           save();
                       if (!m_later.isActive())
                           m_later.start();
                   });
    }
    if (m_left == 0)
        save();
    show();
    emit songsChanged();
}

// ---- 見せる

void SongLibrary::setBy(const QString &by)
{
    if (by == m_by && m_inside.isNull())
        return;
    m_by = by == QLatin1String("album") ? by : QStringLiteral("artist");
    leave();
}

void SongLibrary::setWords(const QString &words)
{
    if (words == m_words)
        return;
    m_words = words;
    show();
    emit placeChanged();
}

void SongLibrary::enter(const QString &place)
{
    m_inside = place.isNull() ? QStringLiteral("") : place;
    for (const Row &row : std::as_const(m_rows)) {
        if (row.place == m_inside && !row.kind.isEmpty() && row.kind != QLatin1String("song"))
            m_insideName = row.text;
    }
    show();
    emit placeChanged();
}

void SongLibrary::leave()
{
    m_inside = QString();
    m_insideName.clear();
    show();
    emit placeChanged();
}

QStringList SongLibrary::songsIn(const QList<Row> &rows)
{
    QStringList paths;
    for (const Row &row : rows) {
        if (row.kind == QLatin1String("song"))
            paths << row.path;
    }
    return paths;
}

QStringList SongLibrary::shownSongs() const
{
    return songsIn(m_rows);
}

QStringList SongLibrary::songsAt(int at) const
{
    if (at < 0 || at >= m_rows.size())
        return {};
    const Row &row = m_rows[at];
    if (row.kind == QLatin1String("song"))
        return {row.path};
    if (row.kind == QLatin1String("heading"))
        return songsIn(m_rows.mid(at + 1, row.count));
    return songsIn(rows(m_songs, m_by, row.place.isNull() ? QStringLiteral("") : row.place, {}));
}

// 替わった所だけを直す。読んでいる途中でも、見ている場所が動かないように
void SongLibrary::show()
{
    const QList<Row> now = rows(m_songs, m_by, m_inside, m_words);
    qsizetype head = 0;
    while (head < now.size() && head < m_rows.size() && now[head] == m_rows[head])
        ++head;
    qsizetype tail = 0;
    while (tail < now.size() - head && tail < m_rows.size() - head
           && now[now.size() - 1 - tail] == m_rows[m_rows.size() - 1 - tail])
        ++tail;
    if (const qsizetype gone = m_rows.size() - head - tail; gone > 0) {
        beginRemoveRows({}, int(head), int(head + gone - 1));
        m_rows.remove(head, gone);
        endRemoveRows();
    }
    if (const qsizetype come = now.size() - head - tail; come > 0) {
        beginInsertRows({}, int(head), int(head + come - 1));
        m_rows = now;
        endInsertRows();
    }
}

int SongLibrary::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant SongLibrary::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows[index.row()];
    switch (role) {
    case KindRole:
        return row.kind;
    case Qt::DisplayRole:
    case TextRole:
        return row.text;
    case SubRole:
        return row.sub;
    case CountRole:
        return row.count;
    case PathRole:
        return row.path;
    case PlaceRole:
        return row.place;
    default:
        return {};
    }
}

QHash<int, QByteArray> SongLibrary::roleNames() const
{
    return {{KindRole, "kind"}, {TextRole, "text"}, {SubRole, "sub"}, {CountRole, "count"}, {PathRole, "path"}, {PlaceRole, "place"}};
}
