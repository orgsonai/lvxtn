#include "Session.h"

#include "Midi.h"

#include "Remote.h"

#include "Book.h"
#include "Encoder.h"
#include "PictureCache.h"
#include "PlaylistModel.h"
#include "Power.h"
#include "ScreenProfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <utility>

using PlaybackPolicy::Command;
using PlaybackPolicy::Event;
using PlaybackPolicy::Stage;

namespace {

QString dataDirectory(const QString &wanted)
{
    // AppDataLocation は lvxtn/lvxtn と 2 重になるので使わない
    return wanted.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/lvxtn")
        : wanted;
}

} // namespace

Session::Session(QObject *parent, const QString &dataDir)
    : QAbstractListModel(parent)
    , m_home(dataDirectory(dataDir) + QStringLiteral("/playlists"))
    , m_cache(dataDirectory(dataDir) + QStringLiteral("/tracks.json"))
    , m_watched(dataDirectory(dataDir) + QStringLiteral("/watched.json"))
    , m_sections(dataDirectory(dataDir) + QStringLiteral("/sections.json"))
    , m_colors(dataDirectory(dataDir) + QStringLiteral("/colors.json"))
    , m_photo(dataDirectory(dataDir))
    , m_lyricMaker(dataDirectory(dataDir) + QStringLiteral("/lyrics.json"))
    , m_songEditor(dataDirectory(dataDir) + QStringLiteral("/songcuts.json"))
    , m_songJoiner(dataDirectory(dataDir) + QStringLiteral("/songjoin.json"))
    , m_library(dataDirectory(dataDir) + QStringLiteral("/library.json"))
{
    QDir().mkpath(m_home);
    Tab first = makeTab();
    first.folder = QDir::homePath();
    m_tabs << first;
    m_folder.setSort(m_preferences.value(QStringLiteral("list.sort")).toString());
    m_folder.open(first.folder);

    m_list = new PlaylistModel(m_home, &m_pool, &m_cache, this);
    m_list->setLoose();
    m_playlists << m_list;
    m_shownList = m_list;
    watchList(m_list);
    connect(m_list->encoder(), &Encoder::changed, this, &Session::convertingChanged);
    for (const auto signal : {&Session::stageChanged, &Session::playbackChanged, &Session::shownChanged, &Session::currentChanged})
        connect(this, signal, this, &Session::modesChanged);
    connect(&m_folder, &FolderModel::countChanged, this, &Session::modesChanged);
    connect(this, &Session::stageChanged, this, &Session::followList);
    connect(this, &Session::playbackChanged, this, &Session::followList);
    connect(this, &Session::playbackChanged, this, [this] {
        if (const int row = musicRow(); row >= 0)
            emit dataChanged(index(row), index(row), {Qt::DisplayRole, TitleRole, SoundRole});
    });

    m_places = QSettings().value(QStringLiteral("net/places")).toStringList();
    m_pool.setLimit(m_preferences.value(QStringLiteral("encode.parallel")).toInt());
    connect(&m_preferences, &Preferences::changed, this, [this](const QString &key) {
        if (key == QLatin1String("encode.parallel"))
            m_pool.setLimit(m_preferences.value(key).toInt());
        if (key == QLatin1String("video.resume") && !enabled("video.resume"))
            m_watched.clear();
        if (key == QLatin1String("tabs.restore"))
            save(); // 切った時は、覚えた分を消す
        if (key == QLatin1String("music.shuffle"))
            startShuffle();
        if (key == QLatin1String("music.shuffle") || key == QLatin1String("music.playNext") || key == QLatin1String("play.repeat")) {
            queueNext();
            emit modesChanged();
        }
    });

    const auto level = [this] { m_levels.set(enabled("sound.level"), m_preferences.value(QStringLiteral("sound.levelAt")).toDouble()); };
    level();
    connect(&m_preferences, &Preferences::changed, this, [level](const QString &key) {
        if (key.startsWith(QLatin1String("sound.level")))
            level();
    });
    connect(&m_levels, &Leveler::changed, this, [this] {
        if (!m_state.hasMusic)
            return;
        emit musicGainChanged(currentGain());
        queueNext();
    });

    connect(&m_song, &SongDetails::namesChanged, this, &Session::playbackChanged);
    connect(&m_photoBatch, &PhotoBatch::changed, this, &Session::convertingChanged);
    connect(&m_lyricMaker, &LyricMaker::opened, this, &Session::queueNext);

    const auto soundFont = [this] {
        Midi::setFont(Midi::pickFont(m_preferences.value(QStringLiteral("music.soundfont")).toString(), Midi::fontFiles()));
    };
    soundFont();
    connect(&m_preferences, &Preferences::changed, this, [this, soundFont](const QString &key) {
        if (key == QLatin1String("music.soundfont"))
            soundFont();
        if (key == QLatin1String("ai.battery"))
            checkPower();
        if (key == QLatin1String("list.sort"))
            m_folder.setSort(m_preferences.value(key).toString());
        if (key == QLatin1String("image.aiKeep") && !enabled("image.aiKeep"))
            Enhancer::dropKept(); // 残さないと決めたら、もう残っていない方が分かりやすい
    });
    connect(&m_power, &QTimer::timeout, this, &Session::checkPower);
    m_power.start(30000);
    checkPower();

    m_save.setSingleShot(true);
    m_save.setInterval(1000);
    connect(&m_save, &QTimer::timeout, this, &Session::save);
}

Session::~Session()
{
    // TaskPool と TrackCache より先に片付ける
    qDeleteAll(m_playlists);
}

// ---- 起動と保存

void Session::save()
{
    m_save.stop();
    if (!m_restored)
        return; // 戻す前に保存すると、前のタブを消してしまう
    if (!enabled("tabs.restore")) {
        QSettings().remove(QStringLiteral("session"));
        return;
    }
    QJsonArray tabs;
    for (const Tab &tab : std::as_const(m_tabs)) {
        tabs.append(QJsonObject{{QStringLiteral("path"), tab.playlist ? tab.playlist->file() : tab.path},
                                {QStringLiteral("folder"), tab.folder}});
    }
    QJsonArray splits;
    for (const auto &[number, tree] : m_splits)
        splits.append(tree.toJson([this](int id) { return rowOf(id); }));
    const QJsonObject all{{QStringLiteral("tabs"), tabs}, {QStringLiteral("current"), m_current}, {QStringLiteral("splits"), splits}};
    QSettings().setValue(QStringLiteral("session"),
                         QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
}

void Session::restore(const QStringList &paths)
{
    if (m_restored)
        return;
    m_restored = true;
    if (enabled("tabs.restore")) {
        const QJsonObject all =
            QJsonDocument::fromJson(QSettings().value(QStringLiteral("session")).toString().toUtf8()).object();
        const QJsonArray saved = all.value(QLatin1String("tabs")).toArray();
        QList<Tab> tabs;
        int wanted = 0;
        for (qsizetype i = 0; i < saved.size(); ++i) {
            const QJsonObject row = saved[i].toObject();
            Tab tab = makeTab();
            tab.folder = row.value(QLatin1String("folder")).toString();
            if (!QFileInfo(tab.folder).isDir() && !Book::isBook(tab.folder))
                tab.folder = QDir::homePath();
            const QString path = row.value(QLatin1String("path")).toString();
            const MediaKind kind = Media::kindOfPath(path);
            // 曲は鳴らさずに戻すので、フォルダだけ残す
            if (Book::exists(path) && kind != MediaKind::Audio && kind != MediaKind::Folder && kind != MediaKind::Book) {
                tab.path = path;
                tab.kind = kind;
                tab.hold = true;
                if (kind == MediaKind::Playlist)
                    tab.playlist = playlistAt(path);
                if (kind == MediaKind::Playlist && !tab.playlist) {
                    tab.path.clear();
                    tab.kind = MediaKind::Other;
                }
            }
            if (i <= all.value(QLatin1String("current")).toInt())
                wanted = int(tabs.size());
            tabs << tab;
        }
        if (!tabs.isEmpty()) {
            beginResetModel();
            m_tabs = tabs;
            m_current = wanted;
            const QJsonArray splits = all.value(QLatin1String("splits")).toArray();
            for (const QJsonValue &row : splits) {
                const int number = m_nextSplit++;
                const SplitTree tree = SplitTree::fromJson(row, [&](int at) {
                    if (at < 0 || at >= count() || m_tabs[at].split != 0)
                        return 0;
                    m_tabs[at].split = number;
                    return m_tabs[at].id;
                });
                const QList<int> ids = tree.tabs();
                if (ids.size() > 1)
                    m_splits.emplace(number, tree);
                else if (!ids.isEmpty())
                    m_tabs[rowOf(ids.first())].split = 0;
            }
            endResetModel();
            emit currentChanged();
            gather(); // 前の版で、離れて残したもの
            arrive(true, 0);
        }
    }
    QStringList all;
    for (const QString &path : paths)
        all << (Remote::isAddress(path) ? path : QFileInfo(path).absoluteFilePath());
    openAll(all, !m_tabs[m_current].path.isEmpty());
}

// ---- 開く

// ---- ネットワークの場所

namespace {
Session::Connector &connector()
{
    static Session::Connector one;
    return one;
}
} // namespace

void Session::setConnector(const Connector &one)
{
    connector() = one;
}

bool Session::isAway(const QString &path)
{
    return Remote::away(path);
}

void Session::reach(const QStringList &paths, const Reached &then)
{
    const auto next = std::find_if(paths.cbegin(), paths.cend(), &Remote::mountable);
    const int turn = ++m_reaching;
    if (next == paths.cend()) {
        then(paths);
        return;
    }
    if (!connector()) {
        setMessage(tr("この場所にはつなげません: %1").arg(Remote::steady(*next)));
        return;
    }
    const QString url = *next;
    const qsizetype at = next - paths.cbegin();
    setMessage(tr("つないでいます: %1").arg(QUrl(url).host()));
    connector()(url, [self = QPointer(this), paths, then, turn, url, at](const QString &local, const QString &error) {
        if (!self || turn != self->m_reaching)
            return;
        if (local.isEmpty()) {
            self->setMessage(error);
            return;
        }
        self->setMessage({});
        for (PlaylistModel *list : std::as_const(self->m_playlists))
            list->settle(url, local);
        QStringList rest = paths;
        rest[at] = local;
        self->reach(rest, then);
    });
}

bool Session::openPlace(const QString &written)
{
    const QString place = Remote::tidy(written);
    if (place.isEmpty())
        return false;
    if (!Remote::isAddress(place)) {
        open(place);
        return true;
    }
    reach({place}, [this, place](const QStringList &paths) {
        rememberPlace(place);
        open(paths.first());
    });
    return true;
}

void Session::rememberPlace(const QString &place)
{
    const QString kept = Remote::withoutPassword(place);
    m_places.removeAll(kept);
    m_places.prepend(kept);
    m_places = m_places.mid(0, 8);
    QSettings().setValue(QStringLiteral("net/places"), m_places);
    emit placesChanged();
}

void Session::forgetPlace(const QString &place)
{
    m_places.removeAll(place);
    QSettings().setValue(QStringLiteral("net/places"), m_places);
    emit placesChanged();
}

void Session::open(const QString &path, bool inNewTab)
{
    if (Remote::mountable(path)) {
        reach({path}, [this, inNewTab](const QStringList &paths) { open(paths.first(), inNewTab); });
        return;
    }
    setMessage({});
    if (Remote::direct(path)) {
        const MediaKind kind = Media::kindOfName(path);
        if (kind != MediaKind::Video && kind != MediaKind::Audio) {
            setMessage(tr("http で開けるのは、動画と曲だけです: %1").arg(Remote::name(path)));
            return;
        }
        if (kind == MediaKind::Audio) {
            const M3u::Entry song{path, {}, 0, 0, 0, {}, {}, 0};
            openSong(song, {song}, inNewTab);
            openedOutside(path, kind);
            return;
        }
        if (inNewTab || m_current == musicRow())
            newTab();
        put(path, kind);
        Tab &now = m_tabs[m_current];
        now.hold = m_hold;
        openedOutside(path, kind);
        changedStage();
        emit loadVideo(now.id, now.path, m_hold);
        return;
    }
    const QFileInfo info(path);
    const QString absolute = info.absoluteFilePath();
    if (!info.exists() && !Book::exists(absolute)) {
        setMessage(tr("見つかりません: %1").arg(path));
        return;
    }
    const MediaKind kind = Media::kindOfPath(absolute);
    if (kind == MediaKind::Book) {
        const QStringList inside = Book::images(absolute);
        if (inside.isEmpty())
            setMessage(tr("中に、開ける画像がありません: %1").arg(absolute));
        else
            open(inside.first(), inNewTab);
        return;
    }
    PlaylistModel *list = kind == MediaKind::Playlist ? playlistAt(absolute) : nullptr;
    if (kind == MediaKind::Playlist && !list) {
        setMessage(tr("読めませんでした: %1").arg(absolute));
        return;
    }

    if (kind == MediaKind::Folder) {
        if (inNewTab)
            newTab();
        showFolder(absolute);
        return;
    }
    const QString home = m_folder.found(absolute) ? m_folder.path() : Book::folderOf(absolute); // 探した結果から開いたら、結果を出したままにする
    if (kind == MediaKind::Audio) { // 上書きする時は、見ているタブではなく、音楽のタブが相手
        QList<M3u::Entry> all;
        for (const QString &file : FolderModel::files(info.absolutePath(), MediaKind::Audio))
            all << M3u::Entry{file, {}, 0, 0, 0, {}, {}, 0};
        openSong({absolute, {}, 0, 0, 0, {}, {}, 0}, all, inNewTab);
        openedOutside(absolute, kind);
        return;
    }
    if (inNewTab || m_current == musicRow())
        newTab(); // 音楽のタブは置き換えない
    Tab &tab = m_tabs[m_current];
    if (!Media::isBlockDevice(absolute)) {
        tab.folder = home;
        m_folder.open(tab.folder);
    }

    put(absolute, kind);
    Tab &now = m_tabs[m_current];
    now.playlist = list;
    now.hold = m_hold && isVideo(now);
    openedOutside(absolute, kind);
    changedStage();
    if (isVideo(now)) {
        // 音があるかは、読み込んでから分かる。ルールはその時に使う
        emit loadVideo(now.id, now.path, m_hold);
    } else {
        Event event;
        event.kind = list ? Event::OpenPlaylist : Event::OpenImage;
        apply(event, now.id, now.id);
    }
}

void Session::put(const QString &path, MediaKind kind)
{
    Tab &tab = m_tabs[m_current];
    tab.path = path;
    tab.kind = kind;
    tab.playlist = nullptr;
    tab.loaded = false;
    tab.hasSound = false;
    tab.playing = false;
    tab.ended = false;
    changedStage();
}

namespace {
QStringList pathsOf(const QList<QUrl> &urls)
{
    QStringList paths;
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
        else if (const QString address = QString::fromLatin1(url.toEncoded()); Remote::isAddress(address))
            paths << address;
    }
    return paths;
}
} // namespace

void Session::openUrls(const QList<QUrl> &urls, bool inNewTab)
{
    const QStringList paths = pathsOf(urls);
    if (paths.isEmpty()) {
        setMessage(tr("開けない場所です。"));
        return;
    }
    reach(paths, [this, inNewTab](const QStringList &ready) { openAll(ready, inNewTab); });
}

// 1 つずつ別のタブで開く。曲は、音楽のタブ 1 つにまとめて、渡された順に鳴らす
void Session::openAll(const QStringList &paths, bool inNewTab)
{
    QList<M3u::Entry> songs;
    QStringList rest;
    for (const QString &path : paths) {
        const bool song = (Remote::isAddress(path) ? Media::kindOfName(path) : Media::kindOfPath(path)) == MediaKind::Audio;
        if (song && Remote::there(path))
            songs << M3u::Entry{path, {}, 0, 0, 0, {}, {}, 0};
        else
            rest << path;
    }
    if (songs.size() < 2)
        rest = paths;
    for (qsizetype i = 0; i < rest.size(); ++i)
        open(rest[i], inNewTab || (i > 0 && (songs.isEmpty() || rest[i] != songs.first().path))); // 1 曲だけなら、音楽のタブへ
    if (songs.size() < 2)
        return;
    setMessage({});
    openSong(songs.first(), songs, inNewTab);
    openedOutside(songs.first().path, MediaKind::Audio);
}

void Session::useScreenProfile(const QUrl &file)
{
    const QString path = file.toLocalFile();
    if (const QString reason = path.isEmpty() ? QString() : ScreenProfile::problem(path); !reason.isEmpty()) {
        setMessage(reason);
        return;
    }
    m_preferences.set(QStringLiteral("look.screenProfile"), path);
}

bool Session::goodProfile(const QString &path)
{
    // 設定のどれかが変わるたびに聞かれるので、同じものは読み直さない
    static QString known;
    static bool good = false;
    if (std::exchange(known, path) != path)
        good = !path.isEmpty() && ScreenProfile::problem(path).isEmpty();
    return good;
}

bool Session::isSubtitle(const QUrl &url)
{
    return url.isLocalFile() && Media::isSubtitle(url.toLocalFile());
}

void Session::showFolder(const QString &path)
{
    if (!QFileInfo(path).isDir() && !Book::isBook(path))
        return;
    m_tabs[m_current].folder = path;
    m_folder.open(path);
    touchTab(m_current);
}

bool Session::showParentFolder()
{
    const QString from = m_folder.path();
    QDir dir(from);
    if (!dir.cdUp())
        return false;
    showFolder(dir.absolutePath());
    if (!m_climbed.isEmpty() && QFileInfo(m_climbed.last()).absolutePath() != from)
        m_climbed.clear(); // 途中で、別の所へ移っていた
    m_climbed << from;
    return true;
}

bool Session::showChildFolder()
{
    const QString here = m_folder.path();
    const QString head = here.endsWith(QLatin1Char('/')) ? here : here + QLatin1Char('/');
    if (!m_climbed.isEmpty() && QFileInfo(m_climbed.last()).absolutePath() == here) {
        showFolder(m_climbed.takeLast());
        return m_folder.path() != here;
    }
    m_climbed.clear();
    const QString file = path();
    const qsizetype end = file.startsWith(head) ? file.indexOf(QLatin1Char('/'), head.size()) : -1;
    if (end < 0)
        return false;
    showFolder(file.left(end));
    return m_folder.path() != here;
}

bool Session::packed() const
{
    return !Book::of(path()).isEmpty();
}

Spread Session::spread() const
{
    const QString kind = m_preferences.value(QStringLiteral("image.spread")).toString();
    Spread spread;
    spread.on = kind != QLatin1String("single");
    spread.cover = kind == QLatin1String("cover");
    spread.leftward = m_preferences.value(QStringLiteral("image.pageWay")).toString() == QLatin1String("left");
    return spread;
}

QString Session::pageOf(const QString &path) const
{
    const Spread way = spread();
    if (!way.on || path.isEmpty())
        return path;
    // 別の窓や、これから見せるタブのものは、今の一覧とは別のフォルダのことがある
    const QString folder = Book::folderOf(path);
    const QStringList files = m_folder.path() == folder ? m_folder.shown(MediaKind::Image) : FolderModel::files(folder, MediaKind::Image);
    const qsizetype at = files.indexOf(path);
    return at < 0 ? path : way.page(files, at, PictureCache::sizeOf);
}

std::pair<QStringList, int> Session::pagesAround(const QStringList &files, int now) const
{
    const Spread way = spread();
    if (!way.on || now < 0)
        return {files, now};
    const ReadAhead::Settings settings = aheadSettings();
    const int reach = settings.scope == ReadAhead::Scope::Memory ? 40 : settings.ahead; // 大きさを調べる手間がかかるので、ほどほどに
    QStringList pages{way.page(files, now, PictureCache::sizeOf)};
    qsizetype at = now;
    for (int i = 0; i < reach && (at = way.next(files, at, PictureCache::sizeOf)) >= 0; ++i)
        pages << way.page(files, at, PictureCache::sizeOf);
    int before = 0;
    at = now;
    for (; before < reach && (at = way.previous(files, at, PictureCache::sizeOf)) >= 0; ++before)
        pages.prepend(way.page(files, at, PictureCache::sizeOf));
    return {pages, before};
}

void Session::openNeighbor(int step, bool onlyImages, bool single)
{
    const Tab &tab = m_tabs[m_current];
    QString from = tab.path.isEmpty() ? m_now.path : tab.path;
    if (const Spread way = spread(); way.on && !single && tab.kind == MediaKind::Image) {
        const QStringList files = m_folder.shown(MediaKind::Image);
        const qsizetype at = files.indexOf(tab.path);
        if (step > 0 && way.pairs(files, at, PictureCache::sizeOf)) {
            from = files[at + 1]; // もう見えている分は飛ばす
        } else if (step < 0 && at >= 0) {
            const QString before = m_folder.neighbor(from, step, onlyImages ? MediaKind::Image : MediaKind::Other);
            // 間に動画があれば、そちらが先
            if (const qsizetype to = way.previous(files, at, PictureCache::sizeOf); to >= 0 && before == files[at - 1]) {
                open(files[to]);
                return;
            }
        }
    }
    // 音楽のタブでは曲だけ、ほかのタブでは曲のほかをめくる。混ぜると、めくるたびにタブが替わる
    const bool song = m_current == songRow();
    QString next = m_folder.neighbor(from, step, onlyImages ? MediaKind::Image : song ? MediaKind::Audio : MediaKind::Other);
    while (!song && !tab.path.isEmpty() && !next.isEmpty() && Media::kindOfName(next) == MediaKind::Audio)
        next = m_folder.neighbor(next, step, MediaKind::Other);
    if (!next.isEmpty())
        open(next);
}

void Session::makeLyrics()
{
    if (m_now.path.isEmpty())
        setMessage(tr("曲を鳴らしてから、歌詞を作れます。"));
    else if (m_now.part())
        setMessage(tr("1 つのファイルを分けた曲（CUE シート）の歌詞は作れません。曲ごとに変換すると作れます。"));
    else
        m_lyricMaker.open(m_now.path, m_song.lyrics());
}

void Session::editSong()
{
    if (m_now.path.isEmpty()) {
        setMessage(tr("曲を鳴らしてから、編集できます。"));
    } else if (m_now.part()) {
        setMessage(tr("1 つのファイルを分けた曲（CUE シート）は編集できません。曲ごとに変換すると編集できます。"));
    } else if (!QFileInfo(m_now.path).isFile()) {
        setMessage(tr("この場所の曲は編集できません。手元へ写すと編集できます。"));
    } else {
        if (m_state.musicPlaying)
            toggleMusic(); // 編集の画面は、自分で鳴らす
        m_songEditor.open(m_now.path);
    }
}

void Session::joinSongs(PlaylistModel *list)
{
    if (!list)
        return;
    QList<SongJoiner::Source> songs;
    int away = 0;
    for (const PlaylistModel::Entry &entry : list->entries()) {
        if (entry.missing || !QFileInfo(entry.path).isFile()) {
            ++away;
            continue;
        }
        songs.append({entry.path, entry.title, entry.artist, entry.album, entry.start, entry.end, entry.loudness});
    }
    if (songs.isEmpty()) {
        setMessage(tr("つなげる曲がありません。手元のファイルを並べると、つなげます。"));
        return;
    }
    if (away > 0)
        setMessage(tr("%1 曲は、見つからないか手元に無いので外しました。").arg(away));
    if (m_state.musicPlaying)
        toggleMusic();
    m_songJoiner.open(list == m_list ? QStringLiteral("now") : list->file(), list->name(), songs);
}

void Session::readAhead()
{
    const Tab &tab = m_tabs[m_current];
    const QStringList files = tab.kind == MediaKind::Image ? m_folder.shown(MediaKind::Image) : QStringList();
    const int now = int(files.indexOf(tab.path));
    if (const int before = int(files.indexOf(m_readFrom)); before >= 0 && now >= 0 && before != now)
        m_readWay = now > before ? 1 : -1;
    m_readFrom = tab.path;
    const auto [pages, at] = pagesAround(files, now);
    PictureCache::shared().around(pages, at, m_readWay, aheadSettings());
}

ReadAhead::Settings Session::aheadSettings() const
{
    const QString by = m_preferences.value(QStringLiteral("image.aheadBy")).toString();
    ReadAhead::Settings settings;
    settings.scope = by == QLatin1String("range") ? ReadAhead::Scope::Range
        : by == QLatin1String("memory")           ? ReadAhead::Scope::Memory
                                                  : ReadAhead::Scope::Both;
    settings.ahead = m_preferences.value(QStringLiteral("image.ahead")).toInt();
    settings.behind = (settings.ahead * 2 + 4) / 5;
    const qint64 chosen = m_preferences.value(QStringLiteral("image.memory")).toLongLong() << 20;
    settings.memory = chosen > 0 ? chosen : PictureCache::defaultMemory();
    if (enabled("image.ai") && Enhancer::shared().installed())
        settings.memory /= 2; // 元の画像と、描き直したもので分ける
    return settings;
}

QString Session::pictureMemory() const
{
    const auto [count, bytes] = PictureCache::shared().used();
    const auto [better, betterBytes] = Enhancer::shared().used();
    const auto mb = [](qint64 size) { return QString::number(size >> 20); };
    const qint64 chosen = m_preferences.value(QStringLiteral("image.memory")).toLongLong() << 20;
    const qint64 most = chosen > 0 ? chosen : PictureCache::defaultMemory();
    QString text = tr("上限は %1 MB（4K の画像で約 %2 枚）。今は %3 枚、%4 MB。")
                       .arg(mb(most)).arg(most / (qint64(3840) * 2160 * 4)).arg(count).arg(mb(bytes));
    if (better > 0)
        text += tr("AI で描き直したものは %1 枚、%2 MB。").arg(better).arg(mb(betterBytes));
    return text;
}

void Session::checkPower()
{
    const bool rests = enabled("ai.battery") && Power::onBattery();
    if (std::exchange(m_aiRests, rests) != rests)
        emit aiRestsChanged();
}

void Session::enhance(const QSizeF &room)
{
    const Tab &tab = m_tabs[m_current];
    QStringList apart;
    for (const Tab &other : std::as_const(m_tabs)) {
        if ((other.apart || (other.id != tab.id && together(other, tab))) && other.kind == MediaKind::Image)
            apart << pageOf(other.path);
    }
    if (room.isEmpty() || (tab.kind != MediaKind::Image && apart.isEmpty())) {
        Enhancer::shared().clear();
        return;
    }
    const QString clean = m_preferences.value(QStringLiteral("image.aiClean")).toString();
    Enhancer::Settings settings;
    settings.drawing = m_preferences.value(QStringLiteral("image.aiKind")).toString() == QLatin1String("drawing");
    settings.clean = clean == QLatin1String("keep") ? 0 : clean == QLatin1String("strong") ? 2 : 1;
    settings.room = room.toSize();
    const ReadAhead::Settings ahead = aheadSettings();
    settings.ahead = ahead.ahead;
    settings.memory = ahead.memory;
    settings.scope = ahead.scope;
    settings.keep = enabled("image.aiKeep");
    settings.also = apart;
    if (tab.kind != MediaKind::Image) {
        settings.ahead = 0; // 別の窓のものだけ
        settings.scope = ReadAhead::Scope::Range;
        Enhancer::shared().around(apart, 0, 1, settings);
        return;
    }
    const QStringList files = m_folder.shown(MediaKind::Image);
    const int now = int(files.indexOf(tab.path));
    if (const auto [pages, at] = pagesAround(files, now); at >= 0)
        Enhancer::shared().around(pages, at, m_readWay, settings);
    else
        Enhancer::shared().around({tab.path}, 0, 1, settings); // 一覧を絞り込んでいて、並びの中に無い
}

void Session::startSlides()
{
    m_slides.start(path());
}

bool Session::stepSlide()
{
    const QStringList all = m_folder.shown(MediaKind::Image);
    const bool mix = m_preferences.value(QStringLiteral("slideshow.order")).toString() == QLatin1String("shuffle");
    const QString now = path();
    QString next = mix ? m_slides.step(all, 1) : all.value(spread().next(all, all.indexOf(now), PictureCache::sizeOf));
    if (next.isEmpty() && enabled("slideshow.repeat") && all.size() > 1) {
        if (mix) {
            m_slides.start(now); // 混ぜ直す。同じ絵が続かないよう、今の絵を 1 枚目にする
            next = m_slides.step(all, 1);
        } else {
            next = all.first();
        }
    }
    if (next.isEmpty() || next == now)
        return false;
    open(next);
    return true;
}

// ---- タブ

bool Session::isVideo(const Tab &tab)
{
    // 知らない形式も、動画として開いてみる
    return !tab.path.isEmpty()
        && (tab.kind == MediaKind::Video || tab.kind == MediaKind::Disc || tab.kind == MediaKind::Other);
}

Stage Session::stageOf(const Tab &tab)
{
    if (isVideo(tab))
        return Stage::Video;
    if (tab.kind == MediaKind::Image)
        return Stage::Image;
    if (tab.kind == MediaKind::Playlist)
        return Stage::Playlist;
    return Stage::Empty;
}

QString Session::titleOf(const Tab &tab) const
{
    if (tab.kind == MediaKind::Audio && tab.id != m_songTab)
        return tab.songTitle;
    if (tab.kind == MediaKind::Audio && m_state.hasMusic)
        return musicTitle();
    if (tab.playlist)
        return tab.playlist->name();
    if (!tab.path.isEmpty())
        return Remote::name(tab.path);
    const QString folder = QDir(tab.folder).dirName();
    return folder.isEmpty() ? tab.folder : folder;
}

int Session::rowOf(int id) const
{
    for (int i = 0; i < count(); ++i) {
        if (m_tabs[i].id == id)
            return i;
    }
    return -1;
}

Session::Tab Session::makeTab()
{
    Tab tab;
    tab.id = m_nextId++;
    return tab;
}

QString Session::kind() const
{
    const Tab &tab = m_tabs[m_current];
    return tab.path.isEmpty() ? QString() : Media::kindName(tab.kind);
}

// 今のタブの再生の様子を、タブの側に書き残す
void Session::leaveCurrent(const Tab &entering)
{
    Tab &tab = m_tabs[m_current];
    if (!isVideo(tab) || !tab.loaded)
        return;
    tab.hasSound = m_state.videoHasSound;
    tab.playing = m_state.videoPlaying;
    tab.ended = m_state.videoEnded;
    tab.inBackground = tab.apart || together(tab, entering) ? !tab.ended : tab.playing && enabled("video.keepInBackground");
}

Event Session::arrival(const Tab &tab, bool closing) const
{
    Event event;
    event.kind = Event::ShowTab;
    event.stage = stageOf(tab);
    event.closing = closing;
    event.ended = tab.ended;
    // まだ読み込んでいない動画は、音があるものとして待つ。
    // 音楽が一瞬だけ戻って、すぐ止まるのを防ぐ
    event.hasSound = isVideo(tab) && (!tab.loaded || tab.hasSound);
    event.wasPlaying = tab.loaded && tab.playing;
    event.stillPlaying = tab.inBackground && tab.playing;
    event.counted = tab.inBackground && !tab.playing;
    return event;
}

void Session::arrive(bool closing, int leaving)
{
    const Tab now = m_tabs[m_current];
    const bool waiting = now.kind == MediaKind::Audio && now.id != m_songTab;
    const bool sounding = m_state.musicPlaying;
    m_tabs[m_current].inBackground = false;
    m_tabs[m_current].seen = ++m_seen;
    m_tabs[m_current].resting = false; // 見えると、画面の側が起こす
    Event event = arrival(now, closing);
    if (const int from = rowOf(leaving); from >= 0) {
        const bool stays = together(m_tabs[from], now);
        event.apart = m_tabs[from].apart || stays;
        if (stays && isVideo(m_tabs[from]) && !m_tabs[from].loaded) {
            event.apart = false; // 読み込みの途中。前の動画はもう無い。数えるのは、読み込んでから
            event.closing = true;
        }
    }
    // 一緒に出すもの、今のタブ、隠すもの、の順。間で音楽が一瞬だけ鳴るのを防ぐ
    const QList<int> before = std::exchange(m_shown, {});
    for (const Tab &tab : std::as_const(m_tabs)) {
        if (tab.id != now.id && together(tab, now))
            m_shown << tab.id;
    }
    for (int id : std::as_const(m_shown)) {
        if (!before.contains(id) && id != leaving)
            reveal(id);
    }
    apply(event, leaving, now.id);
    for (int id : before) {
        if (!m_shown.contains(id) && id != now.id)
            conceal(id);
    }
    emit splitChanged();
    m_folder.open(now.folder);
    changedStage();
    if (isVideo(now) && !now.loaded)
        emit loadVideo(now.id, now.path, now.hold);
    if (waiting)
        wakeSong(sounding);
    restTabs();
}

// 行き来しやすいよう、最近見た 2 つはそのまま残す
void Session::restTabs()
{
    QList<Tab *> hidden;
    for (int row = 0; row < m_tabs.size(); ++row) {
        Tab &tab = m_tabs[row];
        if (row != m_current && !tab.apart && !m_shown.contains(tab.id) && tab.kind == MediaKind::Video && tab.loaded && !tab.inBackground)
            hidden << &tab;
    }
    std::sort(hidden.begin(), hidden.end(), [](const Tab *a, const Tab *b) { return a->seen > b->seen; });
    QList<int> ids;
    for (qsizetype i = 2; i < hidden.size(); ++i) {
        if (!std::exchange(hidden[i]->resting, true))
            ids << hidden[i]->id;
    }
    for (int id : std::as_const(ids))
        emit restVideo(id);
}

void Session::activate(int index)
{
    if (index < 0 || index >= count() || index == m_current || m_tabs[index].apart)
        return;
    leaveCurrent(m_tabs[index]);
    const int leaving = currentId();
    m_current = index;
    emit currentChanged();
    arrive(false, leaving);
}

void Session::activateNext(int step)
{
    int row = m_current;
    do {
        row = (row + (step < 0 ? count() - 1 : 1)) % count();
    } while (m_tabs[row].apart);
    activate(row);
}

int Session::stripCount() const
{
    return int(std::count_if(m_tabs.cbegin(), m_tabs.cend(), [](const Tab &tab) { return !tab.apart; }));
}

int Session::besideRow(int row) const
{
    for (int i = row + 1; i < count(); ++i) {
        if (!m_tabs[i].apart)
            return i;
    }
    for (int i = row - 1; i >= 0; --i) {
        if (!m_tabs[i].apart)
            return i;
    }
    return -1;
}

void Session::detach()
{
    const Tab now = m_tabs[m_current];
    const bool movie = now.kind == MediaKind::Video;
    if (now.path.isEmpty() || (!movie && now.kind != MediaKind::Image)) {
        setMessage(tr("別の窓にできるのは、動画と画像のタブです。"));
        return;
    }
    if (movie && !now.loaded)
        return; // 開いている途中
    if (besideRow(m_current) < 0) {
        Tab empty = makeTab();
        empty.folder = now.folder;
        beginInsertRows({}, m_current + 1, m_current + 1);
        m_tabs.insert(m_current + 1, empty);
        endInsertRows();
    }
    const int partner = now.split ? rowOf(m_splits.at(now.split).next(now.id)) : -1;
    takeOut(now.id);
    m_tabs[m_current].apart = true;
    activate(partner >= 0 ? partner : besideRow(m_current));
    touchTab(rowOf(now.id)); // ここで画面が移る
    emit dataChanged(index(0), index(count() - 1), {SplitRole, AreaRole, FirstRole, LastRole});
}

QString Session::pack(int id, const QVariantMap &extra)
{
    const int row = rowOf(id);
    if (row < 0)
        return {};
    const Tab &tab = m_tabs[row];
    if (tab.playlist)
        tab.playlist->flush(); // 向こうは、ファイルから読む
    m_photo.flush();
    QJsonObject all = QJsonObject::fromVariantMap(extra);
    all.insert(QLatin1String("path"), tab.playlist ? tab.playlist->file() : tab.path);
    all.insert(QLatin1String("folder"), tab.folder);
    const bool waits = tab.kind == MediaKind::Audio && tab.id != m_songTab;
    if (row != musicRow() && !waits)
        return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));

    // 音楽のタブ。今の曲と、その後に続く並びも渡す
    all.insert(QLatin1String("playing"), !waits && m_state.musicPlaying);
    if (waits)
        all.insert(QLatin1String("position"), tab.songAt);
    if (tab.playlist) {
        all.insert(QLatin1String("row"), m_source->current());
        return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
    }
    QJsonArray songs;
    const auto add = [&songs](const auto &song) {
        songs.append(QJsonObject{{QLatin1String("path"), song.path}, {QLatin1String("title"), song.title},
                                 {QLatin1String("duration"), song.duration}, {QLatin1String("start"), song.start},
                                 {QLatin1String("end"), song.end}, {QLatin1String("artist"), song.artist},
                                 {QLatin1String("album"), song.album}, {QLatin1String("track"), song.track}});
    };
    const QList<M3u::Entry> line = waits ? tab.songs : songsNow();
    const M3u::Entry song = waits ? tab.song : m_now;
    for (const M3u::Entry &entry : line)
        add(entry);
    int now = -1;
    if (!waits && m_source) {
        now = m_source->current();
    } else {
        for (int i = 0; i < line.size() && now < 0; ++i) {
            if (line[i].key() == song.key())
                now = i;
        }
    }
    if (now < 0) { // 並びから外した曲を、まだ鳴らしている
        songs = {};
        add(song);
        now = 0;
    }
    all.insert(QLatin1String("songs"), songs);
    all.insert(QLatin1String("row"), now);
    return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
}

int Session::unpack(const QString &packed)
{
    const QJsonObject all = QJsonDocument::fromJson(packed.toUtf8()).object();
    if (all.isEmpty())
        return 0;
    const QString path = all.value(QLatin1String("path")).toString();
    const bool playing = all.value(QLatin1String("playing")).toBool(true);
    const int row = all.value(QLatin1String("row")).toInt(-1);
    const bool fresh = !m_tabs[m_current].path.isEmpty();
    const double from = all.value(QLatin1String("position")).toDouble(-1);
    if (path.isEmpty()) {
        if (fresh)
            newTab();
        showFolder(all.value(QLatin1String("folder")).toString());
        return currentId();
    }
    m_from = from;
    m_hold = !playing;
    QList<M3u::Entry> songs;
    for (const QJsonValue &value : all.value(QLatin1String("songs")).toArray()) {
        const QJsonObject song = value.toObject();
        const auto text = [&song](const char *key) { return song.value(QLatin1String(key)).toString(); };
        const auto number = [&song](const char *key) { return song.value(QLatin1String(key)).toDouble(); };
        songs << M3u::Entry{text("path"), text("title"), number("duration"), number("start"), number("end"),
                            text("artist"), text("album"), int(number("track"))};
    }
    bool music = false;
    if (row >= 0 && row < songs.size() && Remote::there(songs[row].path)) {
        setMessage({});
        openSong(songs[row], songs, fresh);
        music = true;
    } else {
        open(path, fresh);
        if (m_tabs[m_current].playlist && m_tabs[m_current].playlist->file() == path && row >= 0) {
            playRow(row);
            music = true;
        }
    }
    m_from = -1;
    m_hold = false;
    if (music && !playing && m_state.musicPlaying)
        toggleMusic();
    const Tab &now = m_tabs[m_current];
    return (now.playlist ? now.playlist->file() : now.path) == path ? now.id : 0;
}

void Session::letGo(int id)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    const Tab gone = m_tabs[row];
    const bool playing = row == m_current ? m_state.videoPlaying : gone.playing;
    if (isVideo(gone) && gone.hasSound && playing)
        m_state.musicHeld = false; // 続きは向こうで鳴っている。重ねて鳴らさない
    close(row);
    if (!m_closed.isEmpty() && m_closed.last().id == id)
        m_closed.removeLast(); // 閉じたのではないので、戻す相手にしない
    // 向こうで変えたものを、こちらの古い中身で上書きしないように、次に開く時は読み直す
    PlaylistModel *list = gone.playlist;
    if (!list || list == m_list || list == m_source || list == m_shownList || list == m_listed || list == m_joined
        || list->encoder()->running() || std::any_of(m_tabs.cbegin(), m_tabs.cend(), [list](const Tab &tab) { return tab.playlist == list; })
        || std::any_of(m_closed.cbegin(), m_closed.cend(), [list](const Tab &tab) { return tab.playlist == list; }))
        return;
    m_playlists.removeOne(list);
    list->deleteLater();
}

void Session::attach(int id)
{
    const int row = rowOf(id);
    if (row < 0 || !m_tabs[row].apart)
        return;
    const Tab before = m_tabs[m_current];
    m_tabs[row].apart = false;
    touchTab(row);
    activate(row);
    if (before.path.isEmpty())
        close(rowOf(before.id)); // 空のタブは残さない
}

void Session::toggleApart(int id)
{
    const int row = rowOf(id);
    if (row < 0 || !m_tabs[row].apart || !m_tabs[row].loaded)
        return;
    Tab &tab = m_tabs[row];
    tab.playing = !tab.playing;
    if (!tab.playing) {
        emit pauseVideo(id);
        return;
    }
    Event event;
    event.kind = Event::PlayApart;
    event.hasSound = tab.hasSound;
    event.counted = std::exchange(tab.inBackground, true);
    tab.ended = false;
    apply(event, id, id);
    emit playVideo(id);
}

void Session::stepApart(int id, int step)
{
    const int row = rowOf(id);
    if (row < 0 || !m_tabs[row].apart || m_tabs[row].kind != MediaKind::Image)
        return;
    const QStringList all = FolderModel::files(Book::folderOf(m_tabs[row].path), MediaKind::Image);
    const qsizetype now = all.indexOf(m_tabs[row].path);
    const qsizetype next = step > 0 ? spread().next(all, now, PictureCache::sizeOf) : spread().previous(all, now, PictureCache::sizeOf);
    if (next < 0 || next >= all.size())
        return;
    m_tabs[row].path = all[next];
    touchTab(row);
}

// ---- 画面の分割

QRectF Session::areaOf(const Tab &tab) const
{
    const auto found = m_splits.find(tab.split);
    return found == m_splits.end() ? QRectF(0, 0, 1, 1) : found->second.area(tab.id);
}

QVariantList Session::splitLines() const
{
    QVariantList all;
    if (const auto found = m_splits.find(split()); found != m_splits.end()) {
        for (const SplitTree::Line &line : found->second.lines()) {
            all << QVariantMap{{QStringLiteral("area"), line.area},
                               {QStringLiteral("down"), line.down},
                               {QStringLiteral("part"), line.part}};
        }
    }
    return all;
}

int Session::loneRow(int row) const
{
    const auto lone = [this](int i) { return !m_tabs[i].apart && m_tabs[i].split == 0; };
    for (int i = row + 1; i < count(); ++i) {
        if (lone(i))
            return i;
    }
    for (int i = row - 1; i >= 0; --i) {
        if (lone(i))
            return i;
    }
    return -1;
}

// 組から外す。残りが 1 つなら、組もなくなる
void Session::takeOut(int id)
{
    const int row = rowOf(id);
    if (row < 0 || m_tabs[row].split == 0)
        return;
    const auto found = m_splits.find(std::exchange(m_tabs[row].split, 0));
    found->second.remove(id);
    if (const QList<int> rest = found->second.tabs(); rest.size() < 2) {
        for (int last : rest)
            m_tabs[rowOf(last)].split = 0;
        m_splits.erase(found);
    }
}

// 見えるようになった。離れる前に動いていた動画は、続きから動かす
void Session::reveal(int id)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    Tab &tab = m_tabs[row];
    tab.resting = false;
    if (!isVideo(tab))
        return;
    if (!tab.loaded) {
        if (tab.hold) // 前回のタブで、まだ一度も出していない
            emit loadVideo(id, tab.path, true);
        return;
    }
    if (tab.inBackground || !tab.playing)
        return;
    tab.inBackground = true;
    Event event;
    event.kind = Event::PlayApart;
    event.hasSound = tab.hasSound;
    apply(event, id, id);
    emit playVideo(id);
}

void Session::conceal(int id)
{
    const int row = rowOf(id);
    if (row < 0 || m_tabs[row].apart)
        return;
    Tab &tab = m_tabs[row];
    if (!tab.inBackground || (tab.playing && enabled("video.keepInBackground")))
        return;
    tab.inBackground = false;
    if (tab.playing)
        emit pauseVideo(id);
    if (tab.hasSound) {
        Event event;
        event.kind = Event::BackgroundVideoEnded;
        apply(event, id, id);
    }
}

void Session::regroup()
{
    gather();
    const QList<int> before = std::exchange(m_shown, {});
    const Tab now = m_tabs[m_current];
    for (const Tab &tab : std::as_const(m_tabs)) {
        if (tab.id != now.id && together(tab, now))
            m_shown << tab.id;
    }
    for (int id : std::as_const(m_shown)) {
        if (!before.contains(id))
            reveal(id);
    }
    for (int id : before) {
        if (!m_shown.contains(id) && id != now.id)
            conceal(id);
    }
    emit dataChanged(index(0), index(count() - 1), {SplitRole, AreaRole, FirstRole, LastRole, SoundRole});
    emit splitChanged();
    restTabs();
    m_save.start();
}

int Session::addEmpty(int row)
{
    Tab empty = makeTab();
    empty.folder = m_tabs[row].folder;
    beginInsertRows({}, row + 1, row + 1);
    m_tabs.insert(row + 1, empty);
    if (m_current > row)
        ++m_current;
    endInsertRows();
    return row + 1;
}

bool Session::full(int split)
{
    const auto found = m_splits.find(split);
    if (found == m_splits.end() || found->second.tabs().size() < 8)
        return false;
    setMessage(tr("並べられるのは 8 つまでです。"));
    return true;
}

void Session::splitTabs(int id, int target, int side)
{
    const int row = rowOf(id);
    if (row < 0 || m_tabs[row].apart || id == target || side < SplitTree::Left || side > SplitTree::Below)
        return;
    if (target == 0) {
        int other = loneRow(row);
        if (other < 0)
            other = addEmpty(row);
        target = m_tabs[other].id;
    }
    const int to = rowOf(target);
    if (to < 0 || m_tabs[to].apart)
        return;
    if (!together(m_tabs[row], m_tabs[to]) && full(m_tabs[to].split))
        return;
    takeOut(id);
    if (m_tabs[to].split == 0) {
        m_tabs[to].split = m_nextSplit++;
        m_splits.emplace(m_tabs[to].split, SplitTree(target));
    }
    m_tabs[rowOf(id)].split = m_tabs[to].split;
    m_splits.at(m_tabs[to].split).put(target, id, SplitTree::Side(side));
    // タブの列でも、となりに並べる
    const int from = rowOf(id);
    const bool after = side == SplitTree::Right || side == SplitTree::Below;
    moveTab(from, from < to ? (after ? to : to - 1) : (after ? to + 1 : to));
    regroup();
}

void Session::splitNext(bool down)
{
    if (full(split()))
        return;
    const int id = currentId();
    const SplitTree::Side side = down ? SplitTree::Below : SplitTree::Right;
    if (const int row = loneRow(m_current); row >= 0) {
        splitTabs(m_tabs[row].id, id, side);
        return;
    }
    // 並べる相手がいない。空の画面を足して、そこへ開けるようにする
    const int added = m_tabs[addEmpty(m_current)].id;
    splitTabs(added, id, side);
    activate(rowOf(added));
}

void Session::splitTurn()
{
    if (const auto found = m_splits.find(split()); found != m_splits.end() && found->second.turn(currentId()))
        regroup();
}

void Session::splitLeave()
{
    if (split() == 0)
        return;
    takeOut(currentId());
    regroup();
}

void Session::splitEnd()
{
    const int number = split();
    if (number == 0)
        return;
    for (Tab &tab : m_tabs) {
        if (tab.split == number)
            tab.split = 0;
    }
    m_splits.erase(number);
    regroup();
}

void Session::focusToward(int side)
{
    if (const auto found = m_splits.find(split()); found != m_splits.end())
        activate(rowOf(found->second.toward(currentId(), SplitTree::Side(side))));
}

void Session::setSplitPart(int line, double part)
{
    const auto found = m_splits.find(split());
    if (found == m_splits.end())
        return;
    found->second.setPart(line, part);
    emit dataChanged(index(0), index(count() - 1), {AreaRole});
    emit splitChanged();
    m_save.start();
}

int Session::insertTab()
{
    Tab tab = makeTab();
    tab.folder = m_tabs[m_current].folder;
    int row = m_current + 1;
    while (row < count() && together(m_tabs[row], m_tabs[m_current]))
        ++row; // 並べている組の間には入れない
    beginInsertRows({}, row, row);
    m_tabs.insert(row, tab);
    endInsertRows();
    return row;
}

void Session::newTab()
{
    activate(insertTab());
}

bool Session::holdsMusic(int index) const
{
    if (index < 0 || index != musicRow())
        return false;
    // 同じプレイリストのタブがほかにもあれば、音楽はそちらに残る
    const Tab &gone = m_tabs[index];
    return std::none_of(m_tabs.cbegin(), m_tabs.cend(), [&](const Tab &tab) {
        return tab.id != gone.id && gone.playlist && tab.playlist == gone.playlist;
    });
}

void Session::close(int index)
{
    if (index < 0 || index >= count())
        return;
    const Tab gone = m_tabs[index];
    if (holdsMusic(index))
        endMusic();
    if (!gone.path.isEmpty()) {
        m_closed << gone;
        if (m_closed.size() > 20)
            m_closed.removeFirst();
    }
    const int partner = gone.split ? m_splits.at(gone.split).next(gone.id) : 0;
    takeOut(gone.id);

    if (gone.inBackground && gone.hasSound) {
        Event event;
        event.kind = Event::BackgroundVideoEnded;
        apply(event, 0, 0);
    }
    if (!gone.apart && stripCount() == 1) {
        if (gone.path.isEmpty())
            return;
        // 最後の 1 つは、空のタブに替える
        Tab empty = makeTab();
        empty.folder = gone.folder;
        beginInsertRows({}, index + 1, index + 1);
        m_tabs.insert(index + 1, empty);
        endInsertRows();
    }
    const bool wasCurrent = index == m_current;
    const int nextId = wasCurrent ? partner ? partner : m_tabs[besideRow(index)].id : currentId();
    beginRemoveRows({}, index, index);
    m_tabs.removeAt(index);
    m_current = rowOf(nextId);
    endRemoveRows();
    emit currentChanged();
    if (gone.split) // 残ったものが見えたままになるように、今のタブが決まってから知らせる
        emit dataChanged(this->index(0), this->index(count() - 1), {SplitRole, AreaRole, FirstRole, LastRole});
    if (wasCurrent)
        arrive(true, 0);
    else
        regroup();
    m_save.start();
}

void Session::reopen()
{
    if (m_closed.isEmpty())
        return;
    const Tab tab = m_closed.takeLast();
    // プレイリストは、閉じた後に名前が変わっていることがある
    open(tab.playlist ? tab.playlist->file() : tab.path, !m_tabs[m_current].path.isEmpty());
}

void Session::moveTab(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= count() || to >= count())
        return;
    const int id = currentId();
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_tabs.move(from, to);
    m_current = rowOf(id);
    endMoveRows();
    emit dataChanged(index(0), index(count() - 1), {FirstRole, LastRole});
    emit currentChanged();
    m_save.start();
}

void Session::gather(int id)
{
    const int anchor = rowOf(id) >= 0 ? m_tabs[rowOf(id)].split : 0;
    QList<int> order;
    for (const Tab &tab : std::as_const(m_tabs)) {
        if (order.contains(tab.id) || (anchor != 0 && tab.split == anchor && tab.id != id))
            continue;
        if (tab.split == 0) {
            order << tab.id;
            continue;
        }
        for (const Tab &other : std::as_const(m_tabs)) {
            if (other.split == tab.split)
                order << other.id;
        }
    }
    for (int row = 0; row < order.size(); ++row)
        moveTab(rowOf(order[row]), row);
}

// ---- プレイリスト

void Session::watchList(PlaylistModel *list)
{
    connect(list, &PlaylistModel::gainsChanged, this, [this, list] {
        if (list != m_source)
            return;
        emit musicGainChanged(currentGain());
        queueNext();
    });
    connect(list, &PlaylistModel::contentChanged, this, [this, list] {
        if (list == m_source)
            queueNext();
        if (list == m_shownList)
            emit modesChanged();
    });
}

PlaylistModel *Session::playlistAt(const QString &file)
{
    for (PlaylistModel *list : std::as_const(m_playlists)) {
        if (list->file() == file)
            return list;
    }
    auto *list = new PlaylistModel(m_home, &m_pool, &m_cache, this);
    if (!list->load(file)) {
        delete list;
        return nullptr;
    }
    m_playlists << list;
    connect(list, &PlaylistModel::fileChanged, this, [this, list] {
        for (int row = 0; row < count(); ++row) {
            if (m_tabs[row].playlist == list) {
                m_tabs[row].path = list->file();
                touchTab(row);
            }
        }
        emit stageChanged();
        emit keptChanged();
    });
    watchList(list);
    connect(list->encoder(), &Encoder::changed, this, &Session::convertingChanged);
    return list;
}

void Session::newPlaylist(const QStringList &songs)
{
    const QString file = createKept({});
    if (file.isEmpty())
        return;
    const QString folder = m_tabs[m_current].folder;
    open(file, !m_tabs[m_current].path.isEmpty());
    showFolder(folder); // 曲を足しやすいよう、一覧は今のフォルダのままにする
    if (playlist() && !songs.isEmpty())
        addSongs(playlist(), songs);
}

void Session::addSongs(PlaylistModel *list, const QStringList &songs)
{
    QStringList paths;
    QList<M3u::Entry> parts;
    const auto flush = [&] { // 並びを変えずに足す
        if (!paths.isEmpty())
            list->addPaths(std::exchange(paths, {}));
        if (!parts.isEmpty())
            list->addEntries(std::exchange(parts, {}));
    };
    for (const QString &song : songs) {
        const M3u::Entry entry = m_library.entry(song);
        if (entry.part() ? !paths.isEmpty() : !parts.isEmpty())
            flush();
        if (entry.part())
            parts << entry;
        else
            paths << song;
    }
    flush();
}

void Session::addToPlaylist(const QString &file, const QStringList &songs)
{
    if (file.isEmpty()) {
        newPlaylist(songs);
        return;
    }
    PlaylistModel *list = playlistAt(file);
    if (!list) {
        setMessage(tr("読めませんでした: %1").arg(file));
        return;
    }
    addSongs(list, songs);
    setMessage(tr("「%1」に足しました。").arg(list->name()));
}

QVariantList Session::playlists() const
{
    QVariantList result;
    const QStringList files = FolderModel::files(m_home, MediaKind::Playlist);
    for (const QString &file : files) {
        result << QVariantMap{{QStringLiteral("name"), QFileInfo(file).completeBaseName()},
                              {QStringLiteral("path"), file}};
    }
    return result;
}

int Session::converting() const
{
    int songs = 0;
    for (const PlaylistModel *list : m_playlists) {
        if (list->encoder()->running())
            songs += list->encoder()->waiting();
    }
    return songs + m_photoBatch.left();
}

// ---- 音楽

QString Session::musicTitle() const
{
    if (m_source && m_source->current() >= 0)
        return m_source->data(m_source->index(m_source->current()), PlaylistModel::TitleRole).toString();
    if (m_now.part())
        return m_now.title;
    return m_song.title().isEmpty() ? Remote::name(m_now.path) : m_song.title();
}

QString Session::musicArtist() const
{
    if (m_source && m_source->current() >= 0)
        return m_source->data(m_source->index(m_source->current()), PlaylistModel::ArtistRole).toString();
    if (m_now.part() && !m_now.artist.isEmpty())
        return m_now.artist;
    return m_song.artist();
}

double Session::currentGain()
{
    return levelled(m_source ? m_source->playbackGain(m_source->current()) : 0, m_now);
}

double Session::levelled(double gain, const M3u::Entry &song)
{
    return m_levels.on() ? m_levels.gain(song.path, song.start, song.end) : gain;
}

QVariantMap Session::levelOf(bool video) const
{
    return video ? m_levels.seen(path()) : m_state.hasMusic ? m_levels.seen(m_now.path, m_now.start, m_now.end) : m_levels.seen({});
}

void Session::sendStart()
{
    emit startMusic(m_now.path, currentGain(), m_now.start, m_now.end, std::max(0.0, m_from));
}

void Session::startCurrentMusic(bool byUser, bool go)
{
    if (m_joined && m_joined == m_source && m_source->current() >= 0)
        m_joined = nullptr;
    m_song.open(m_now.path, m_now.part());
    placeSong(go);
    if (byUser) {
        Event event;
        event.kind = Event::OpenMusic;
        apply(event, currentId(), currentId());
    } else {
        // 曲が終わって次へ進んだだけ。画面の（音の無い）動画は止めない
        sendStart();
        emit playbackChanged();
    }
    queueNext();
}

// 次に鳴る曲を先に知らせて、曲間をあけない。何を鳴らすかは、終わった時に musicEnded が改めて決める
bool Session::goesOn() const
{
    return (enabled("music.playNext") || enabled("music.shuffle") || repeats("all")) && m_lyricMaker.path().isEmpty();
}

void Session::queueNext()
{
    m_overlaps = false;
    if (!m_state.hasMusic || !m_lyricMaker.path().isEmpty()) {
        if (m_state.hasMusic)
            emit queueMusic({}, 0, 0, 0);
        return;
    }
    M3u::Entry coming;
    double gain = 0;
    const bool repeat = repeats("all");
    const bool shuffle = enabled("music.shuffle");
    if (repeats("one")) {
        coming = m_now;
        gain = currentGain();
    } else if (m_source && (goesOn() || m_source == m_list)) {
        const int now = m_source->current();
        int row = shuffle ? rowOfKey(m_source, m_shuffle.peek(shuffleKeys(m_source))) : now < 0 && m_joined != m_source ? -1 : m_source->playableFrom(now + 1, 1);
        if (row < 0 && repeat && !shuffle && now >= 0)
            row = m_source->playableFrom(0, 1);
        if (row >= 0 && !isMovie(m_source, row) && !Remote::mountable(m_source->entries().at(row).path)) {
            const PlaylistModel::Entry &entry = m_source->entries().at(row);
            coming.path = entry.path;
            coming.start = entry.start;
            coming.end = entry.end;
            gain = m_source->playbackGain(row);
        }
    } else if (!m_source && goesOn()) {
        const qsizetype at = shuffle ? queued(m_shuffle.peek(shuffleKeys(nullptr))) : nextInQueue(1);
        if (at >= 0)
            coming = m_queue.value(at);
    }
    if (!coming.path.isEmpty())
        gain = levelled(gain, coming); // 次の曲も、ここで測っておく
    // 1 つのファイルの続きの所なら、もともと切れ目が無い。重ねると同じ所が 2 度鳴る
    const bool seamless = coming.start > 0 && coming.path == m_now.path && std::abs(m_now.end - coming.start) < 0.01;
    m_overlaps = !coming.path.isEmpty() && !seamless;
    // 音量が違う曲を続けると、前の曲の終わりに次の音量がかかる。その時は間をあけて替える
    if (std::abs(gain - currentGain()) > 0.05)
        coming.path.clear();
    emit queueMusic(coming.path, gain, coming.start, coming.end);
}

int Session::songRow() const
{
    for (int row = 0; row < count(); ++row) {
        if (m_tabs[row].id == m_songTab && m_tabs[row].kind == MediaKind::Audio && !m_tabs[row].path.isEmpty())
            return row;
    }
    return -1;
}

int Session::musicRow() const
{
    if (const int row = songRow(); row >= 0)
        return row;
    for (int row = 0; m_source && m_state.hasMusic && row < count(); ++row) {
        if (m_tabs[row].playlist == m_source)
            return row;
    }
    return -1;
}

void Session::showMusic()
{
    activate(musicRow());
}

void Session::placeSong(bool go)
{
    int row = songRow();
    if (row < 0 && std::any_of(m_tabs.cbegin(), m_tabs.cend(), [this](const Tab &tab) { return m_source && tab.playlist == m_source; }))
        return; // プレイリストのタブが、音楽のタブを兼ねる
    const bool fresh = row < 0;
    if (fresh)
        row = m_tabs[m_current].path.isEmpty() ? m_current : insertTab();
    if (go)
        m_state.musicHeld = false; // 替わる前の曲が、移る間に一瞬だけ戻らないように
    const bool found = m_folder.found(m_now.path);
    const QString home = found ? m_folder.path() : QFileInfo(m_now.path).absolutePath();
    if (go && found)
        m_tabs[row].folder = home; // タブを移る時に、一覧がよそへ行かないように
    if (go && row != m_current)
        activate(row);
    Tab &tab = m_tabs[row];
    m_songTab = tab.id;
    if ((go || fresh) && !Remote::isAddress(m_now.path)) {
        tab.folder = home;
        if (row == m_current)
            m_folder.open(tab.folder);
    }
    tab.path = m_now.path;
    tab.kind = MediaKind::Audio;
    if (row == m_current)
        changedStage();
    else
        touchTab(row);
}

void Session::endMusic()
{
    if (!m_state.hasMusic)
        return;
    emit queueMusic({}, 0, 0, 0);
    Event event;
    event.kind = Event::CloseMusic;
    if (m_source)
        m_source->setCurrent(-1);
    m_source = nullptr;
    m_joined = nullptr;
    m_queue.clear();
    m_now = {};
    apply(event, 0, 0);
}

QList<M3u::Entry> Session::songsNow() const
{
    if (!m_source)
        return m_queue;
    QList<M3u::Entry> songs;
    for (const PlaylistModel::Entry &entry : m_source->entries())
        songs << M3u::Entry{entry.path, entry.title, entry.duration, entry.start, entry.end, entry.artist, entry.album, entry.track};
    return songs;
}

void Session::parkSong()
{
    const int row = songRow();
    if (row < 0)
        return;
    m_parkedAt = 0;
    emit songParking();
    Tab &tab = m_tabs[row];
    tab.songs = songsNow();
    tab.song = m_now;
    tab.songTitle = musicTitle();
    tab.songAt = m_parkedAt;
    m_songTab = 0;
    touchTab(row);
}

// 音楽はアプリ全体で 1 つ。曲のタブへ移ると、そのタブの曲に替わる。
// 鳴っていれば続けて鳴らし、止まっていれば止めたままにする。裏の動画も止めない
void Session::wakeSong(bool plays)
{
    const Tab tab = m_tabs[m_current];
    parkSong();
    if (m_source)
        m_source->setCurrent(-1);
    m_source = nullptr;
    m_joined = nullptr;
    m_queue = tab.songs;
    m_now = tab.song;
    m_songTab = tab.id;
    m_shuffle.start(musicKey());
    m_song.open(m_now.path, m_now.part());
    m_from = tab.songAt;
    sendStart();
    m_from = -1;
    m_state.hasMusic = true;
    m_state.musicPlaying = plays;
    if (plays)
        m_state.musicHeld = false;
    else
        emit pauseMusic();
    changedStage();
    emit playbackChanged();
    queueNext();
}

void Session::openSong(const M3u::Entry &song, const QList<M3u::Entry> &all, bool inNewTab)
{
    if (inNewTab || m_tabs[m_current].path.isEmpty()) // 空のタブで選んだ時も、前の曲のタブは残す
        parkSong();
    if (m_source)
        m_source->setCurrent(-1);
    m_source = nullptr;
    m_joined = nullptr;
    m_queue = all;
    m_now = song;
    m_shuffle.start(musicKey());
    startCurrentMusic(true, true);
}

void Session::playSongs(const QStringList &songs, const QString &song)
{
    const M3u::Entry first = m_library.entry(song);
    if (!Remote::there(first.path)) {
        setMessage(tr("見つかりません: %1").arg(first.path));
        return;
    }
    setMessage({});
    QList<M3u::Entry> all;
    for (const QString &one : songs)
        all << m_library.entry(one);
    openSong(first, all);
}

qsizetype Session::queued(const QString &key) const
{
    for (qsizetype i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].key() == key)
            return i;
    }
    return -1;
}

QString Session::musicKey() const
{
    if (!m_source)
        return m_now.key();
    const int row = m_source->current();
    return row < 0 ? QString() : QString::number(m_source->entries().at(row).id);
}

QStringList Session::shuffleKeys(const PlaylistModel *list) const
{
    QStringList all;
    if (list) {
        for (const PlaylistModel::Entry &entry : list->entries()) {
            if (Remote::there(entry.path))
                all << QString::number(entry.id);
        }
    } else {
        for (const M3u::Entry &entry : m_queue) {
            if (Remote::there(entry.path))
                all << entry.key();
        }
    }
    return all;
}

int Session::rowOfKey(const PlaylistModel *list, const QString &key)
{
    for (int row = 0; list && row < list->count(); ++row) {
        if (QString::number(list->entries().at(row).id) == key)
            return row;
    }
    return -1;
}

bool Session::isMovie(const PlaylistModel *list, int row)
{
    const PlaylistModel::Entry &entry = list->entries().at(row);
    return !entry.part() && Media::kindOfName(entry.path) == MediaKind::Video;
}

int Session::nextInList(PlaylistModel *list, int step)
{
    const int now = list->current();
    const bool repeat = repeats("all");
    if (enabled("music.shuffle")) {
        const QStringList all = shuffleKeys(list);
        int row = rowOfKey(list, m_shuffle.step(all, step));
        if (row < 0 && repeat && step > 0 && now >= 0) {
            m_shuffle.start(QString::number(list->entries().at(now).id)); // 混ぜ直す
            row = rowOfKey(list, m_shuffle.step(all, step));
            return row < 0 ? now : row;
        }
        return row;
    }
    if (now < 0)
        return m_joined == list ? list->playableFrom(step > 0 ? 0 : list->count() - 1, step) : -1; // 外されていて、どこの次か分からない
    const int row = list->playableFrom(now + step, step);
    return row < 0 && repeat ? list->playableFrom(step > 0 ? 0 : list->count() - 1, step) : row;
}

bool Session::playFromList(PlaylistModel *list, int row, int step, bool byUser, bool go)
{
    const int found = list->playableFrom(row, step);
    if (found < 0)
        return false;
    if (const QString path = list->entries().at(found).path; Remote::mountable(path)) {
        // 残してあったプレイリストの、NAS の中のもの。つなぐと、同じ NAS の分はまとめて場所が決まる
        reach({path}, [this, list = QPointer(list), id = list->entries().at(found).id, byUser, go](const QStringList &) {
            if (const int at = list ? rowOfKey(list, QString::number(id)) : -1; at >= 0)
                playFromList(list, at, 1, byUser, go);
        });
        return true;
    }
    if (isMovie(list, found)) {
        showListed(list, found);
        return true;
    }
    if (m_source && m_source != list)
        m_source->setCurrent(-1);
    m_source = list;
    list->setCurrent(found);
    const PlaylistModel::Entry &entry = list->entries().at(found);
    m_now = {entry.path, entry.title, entry.duration, entry.start, entry.end, entry.artist, entry.album, entry.track};
    startCurrentMusic(byUser, go);
    return true;
}

void Session::showListed(PlaylistModel *list, int row)
{
    const QString path = list->entries().at(row).path;
    list->setCurrent(row);
    if (m_joined == list)
        m_joined = nullptr;
    m_listed = list;
    m_listing = true;
    if (m_source == list) {
        // 鳴らしていた曲は、並びから離しておく。今いる所は、動画の方になる
        m_leavesMusic = true;
        m_source = nullptr;
        m_queue = {m_now};
        emit queueMusic({}, 0, 0, 0); // 動画の裏で、待っていた曲へ進まないように
    }
    // 前の動画と同じタブに出す。無くなっていれば今のタブ、ほかのものを見ていれば新しいタブ
    const int at = rowOf(m_listTab);
    if (at >= 0 && at != m_current && isVideo(m_tabs[at]) && (m_tabs[at].apart || m_shown.contains(m_listTab))) {
        if (m_tabs[at].inBackground && m_tabs[at].hasSound) {
            m_tabs[at].inBackground = false;
            Event event;
            event.kind = Event::BackgroundVideoEnded;
            apply(event, m_listTab, m_listTab);
        }
        Tab &tab = m_tabs[at];
        tab.path = path;
        tab.kind = MediaKind::Video;
        if (!Remote::isAddress(path))
            tab.folder = QFileInfo(path).absolutePath();
        tab.loaded = tab.hasSound = tab.playing = tab.ended = tab.inBackground = false;
        touchTab(at);
        emit loadVideo(m_listTab, path, false);
    } else {
        if (at >= 0 && at != m_current && isVideo(m_tabs[at])) {
            if (!m_tabs[at].inBackground)
                m_tabs[at].playing = false; // すぐ替わるので、前の動画の続きは動かさない
            activate(at);
        }
        const Tab &now = m_tabs[m_current];
        open(path, !now.path.isEmpty() && !isVideo(now));
        m_listTab = currentId();
    }
    m_listing = false;
    emit playbackChanged();
}

// ---- シャッフルとリピートのかかる範囲

PlaylistModel *Session::sideList() const
{
    PlaylistModel *list = playlist() ? playlist() : m_listSide && (m_shownList != m_list || m_own) ? m_shownList : nullptr;
    return list && list->count() > 0 ? list : nullptr;
}

PlaylistModel *Session::rangeList() const
{
    if (isVideo(m_tabs[m_current]))
        return m_listTab == currentId() ? m_listed : nullptr;
    return m_source;
}

bool Session::rangeHere() const
{
    return (!isVideo(m_tabs[m_current]) && !m_state.hasMusic) || sideList() == rangeList();
}

QString Session::repeat() const
{
    return rangeHere() ? m_preferences.value(QStringLiteral("play.repeat")).toString() : QStringLiteral("off");
}

void Session::setListSide(bool on)
{
    if (std::exchange(m_listSide, on) != on)
        emit modesChanged();
}

void Session::toggleShuffle()
{
    const bool on = !shuffle();
    moveRange();
    if (on == enabled("music.shuffle"))
        startShuffle(); // 範囲だけが替わった
    m_preferences.set(QStringLiteral("music.shuffle"), on);
    queueNext();
    emit modesChanged();
}

void Session::cycleRepeat()
{
    const QString now = repeat();
    moveRange();
    m_preferences.set(QStringLiteral("play.repeat"), now == QLatin1String("off") ? QStringLiteral("all")
                                                     : now == QLatin1String("all") ? QStringLiteral("one") : QStringLiteral("off"));
    queueNext();
    emit modesChanged();
}

void Session::startShuffle()
{
    m_shuffle.start(rangeList() && rangeList() != m_source
                        ? rangeList()->current() < 0 ? QString() : QString::number(rangeList()->entries().at(rangeList()->current()).id)
                        : musicKey());
    if (isVideo(m_tabs[m_current]))
        m_clipOrder.start(path());
}

void Session::moveRange()
{
    if (rangeHere())
        return;
    PlaylistModel *list = sideList();
    const bool video = isVideo(m_tabs[m_current]);
    if (PlaylistModel *before = rangeList())
        before->setCurrent(-1);
    m_joined = nullptr;
    if (list) {
        // 今のものが並びの中にあれば、そこから。無ければ、次から並びの頭へ
        const QString key = video ? M3u::Entry{path(), {}, 0, 0, 0, {}, {}, 0}.key() : m_now.key();
        int at = -1;
        for (int row = 0; at < 0 && row < list->count(); ++row) {
            const PlaylistModel::Entry &entry = list->entries().at(row);
            if (entry.path + entry.range() == key)
                at = row;
        }
        list->setCurrent(at);
        if (at < 0)
            m_joined = list;
    }
    if (video) {
        m_listed = list;
        m_listTab = list ? currentId() : 0;
    } else {
        m_source = list;
        if (!list) {
            QStringList files = m_folder.shown(MediaKind::Audio);
            if (files.isEmpty() && !Remote::isAddress(m_now.path))
                files = FolderModel::files(QFileInfo(m_now.path).absolutePath(), MediaKind::Audio);
            m_queue.clear();
            for (const QString &file : std::as_const(files))
                m_queue << M3u::Entry{file, {}, 0, 0, 0, {}, {}, 0};
        }
    }
    startShuffle();
    emit playbackChanged();
}

void Session::leaveList(PlaylistModel *list)
{
    if (m_source == list) {
        m_source = nullptr;
        m_queue = {m_now};
    }
    if (m_listed == list) {
        m_listed = nullptr;
        m_listTab = 0;
    }
    if (m_joined == list)
        m_joined = nullptr;
}

QString Session::rangeName() const
{
    if (const PlaylistModel *list = sideList())
        return list == m_list ? tr("今のプレイリスト（%1）").arg(list->count()) : tr("「%1」（%2）").arg(list->name()).arg(list->count());
    const auto folder = [](const QString &file) { return QFileInfo(file).dir().dirName(); };
    if (isVideo(m_tabs[m_current])) {
        const QStringList files = clips();
        return files.isEmpty() ? tr("この動画") : tr("フォルダ「%1」の動画（%2）").arg(folder(files.first())).arg(files.size());
    }
    QStringList files;
    if (m_state.hasMusic && !m_source) {
        for (const M3u::Entry &entry : m_queue)
            files << entry.path;
        const bool same = std::all_of(files.cbegin(), files.cend(), [&](const QString &file) {
            return QFileInfo(file).path() == QFileInfo(files.first()).path();
        });
        if (!same)
            return tr("選んだ曲（%1）").arg(files.size());
    } else {
        files = m_folder.shown(MediaKind::Audio);
    }
    return files.isEmpty() ? tr("このフォルダ") : tr("フォルダ「%1」の曲（%2）").arg(folder(files.first())).arg(files.size());
}

qsizetype Session::nextInQueue(int step)
{
    const bool repeat = repeats("all");
    if (enabled("music.shuffle")) {
        const QStringList all = shuffleKeys(nullptr);
        qsizetype at = queued(m_shuffle.step(all, step));
        if (at < 0 && repeat && step > 0) {
            m_shuffle.start(m_now.key()); // 混ぜ直す
            at = queued(m_shuffle.step(all, step));
            return at < 0 ? queued(m_now.key()) : at;
        }
        return at;
    }
    const auto from = [&](qsizetype at) {
        while (at >= 0 && at < m_queue.size() && !Remote::there(m_queue[at].path))
            at += step;
        return at >= 0 && at < m_queue.size() ? at : -1;
    };
    const qsizetype at = from(queued(m_now.key()) + step);
    return at < 0 && repeat ? from(step > 0 ? 0 : m_queue.size() - 1) : at;
}

QStringList Session::clips() const
{
    // 一覧で別の所を見ていても、動画のフォルダの並びを使う
    const QStringList shown = m_folder.shown(MediaKind::Video);
    if (shown.contains(path()))
        m_clipFiles = shown;
    return m_clipFiles.contains(path()) ? m_clipFiles : QStringList();
}

QString Session::nextClip(int step)
{
    const QStringList files = clips();
    const bool repeat = repeats("all");
    if (enabled("music.shuffle")) {
        QString next = m_clipOrder.step(files, step);
        if (next.isEmpty() && repeat && step > 0) {
            m_clipOrder.start(path());
            next = m_clipOrder.step(files, step);
        }
        return next;
    }
    const qsizetype at = files.indexOf(path());
    if (at < 0)
        return {};
    return files.value(repeat ? (at + step + files.size()) % files.size() : at + step);
}

void Session::openClip(const QString &path)
{
    m_listing = true; // 範囲の中で動いただけ。並びへは移らない
    open(path);
    m_listing = false;
}

// ---- 残したプレイリスト

void Session::showKept(const QString &file)
{
    PlaylistModel *list = file.isEmpty() ? m_list : playlistAt(file);
    if (!list) {
        setMessage(tr("読めませんでした: %1").arg(file));
        return;
    }
    if (std::exchange(m_shownList, list) != list)
        emit shownChanged();
}

QString Session::createKept(const QString &wanted, const QStringList &songs)
{
    QString name = wanted.simplified();
    name.replace(QLatin1Char('/'), QChar(0xff0f));
    while (name.startsWith(QLatin1Char('.')))
        name.remove(0, 1);
    const QDir dir(m_home);
    const bool plain = !name.isEmpty();
    if (!plain)
        name = tr("プレイリスト");
    QString path = dir.absoluteFilePath(name + QStringLiteral(".m3u8"));
    for (int number = plain ? 2 : 1; !plain || QFileInfo::exists(path); ++number) {
        path = dir.absoluteFilePath(QStringLiteral("%1 %2.m3u8").arg(name).arg(number));
        if (!QFileInfo::exists(path))
            break;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write("#EXTM3U\n") < 0) {
        setMessage(tr("プレイリストを作れませんでした: %1").arg(path));
        return {};
    }
    file.close();
    emit keptChanged();
    showKept(path);
    if (!songs.isEmpty())
        addToPlaylist(path, songs);
    return path;
}

bool Session::keepList(const QString &name)
{
    const QStringList before = FolderModel::files(m_home, MediaKind::Playlist);
    if (!m_list->keepAs(name))
        return false;
    emit keptChanged();
    for (const QString &file : FolderModel::files(m_home, MediaKind::Playlist)) {
        if (!before.contains(file))
            showKept(file);
    }
    return true;
}

bool Session::renameKept(const QString &file, const QString &name)
{
    PlaylistModel *list = playlistAt(file);
    if (!list || list->rename(name))
        return list != nullptr;
    if (!list->message().isEmpty())
        setMessage(list->message());
    return false;
}

bool Session::deleteKept(const QString &file)
{
    PlaylistModel *list = playlistAt(file);
    if (list && list->encoder()->running()) {
        setMessage(tr("「%1」は変換の途中です。終わってから捨ててください。").arg(list->name()));
        return false;
    }
    if (!QFile::moveToTrash(file)) {
        setMessage(tr("ゴミ箱へ移せませんでした: %1").arg(file));
        return false;
    }
    setMessage(tr("「%1」をゴミ箱へ移しました。").arg(QFileInfo(file).completeBaseName()));
    if (list) {
        const bool sounded = m_source == list;
        leaveList(list);
        if (m_shownList == list)
            showKept({});
        for (int row = count() - 1; row >= 0; --row) {
            if (row < count() && m_tabs[row].playlist == list)
                close(row);
        }
        m_closed.removeIf([list](const Tab &tab) { return tab.playlist == list; });
        m_playlists.removeOne(list);
        list->forget();
        list->deleteLater();
        if (sounded) {
            placeSong(false); // タブが兼ねていたので、曲のタブを作る
            queueNext();
        }
        emit playbackChanged();
    }
    emit keptChanged();
    return true;
}

void Session::playShownRow(int row)
{
    if (m_shownList == m_list) {
        playListRow(row);
        return;
    }
    if (row < 0 || row >= m_shownList->count())
        return;
    if (m_shownList->playableFrom(row, 1) != row) {
        setMessage(tr("見つかりません: %1").arg(m_shownList->entries().at(row).path));
        m_shownList->recheck();
        return;
    }
    setMessage({});
    m_shuffle.start(QString::number(m_shownList->entries().at(row).id));
    playFromList(m_shownList, row, 1, true, true);
}

void Session::addUrlsToShown(const QList<QUrl> &urls)
{
    if (m_shownList == m_list) {
        addUrlsToList(urls);
        return;
    }
    reach(pathsOf(urls), [this, list = QPointer(m_shownList)](const QStringList &paths) {
        if (list)
            addSongs(list, paths);
    });
}

void Session::removeFromShown(int row)
{
    if (m_shownList == m_list)
        removeFromList(row);
    else
        m_shownList->removeAt(row);
}

// ---- 今のプレイリスト

bool Session::listSteps() const
{
    return m_listed && m_listTab == currentId() && (m_joined == m_listed || (m_listed->count() > 1 && m_listed->current() >= 0));
}

// 何も足していない間は、再生中のものだけを入れておく
void Session::followList()
{
    if (m_own)
        return;
    const Tab &tab = m_tabs[m_current];
    if (isVideo(tab))
        m_list->keepOnly({tab.path, {}, 0, 0, 0, {}, {}, 0});
    else
        m_list->keepOnly(m_state.hasMusic ? m_now : M3u::Entry());
}

void Session::openedOutside(const QString &path, MediaKind kind)
{
    if (m_listing)
        return;
    const bool song = kind == MediaKind::Audio;
    if (kind == MediaKind::Video)
        m_clipOrder.start(path);
    if (!song && m_listTab == currentId()) {
        m_listTab = 0;
        if (m_listed && m_listed != m_source)
            m_listed->setCurrent(-1);
    }
    if (!m_own || (!song && kind != MediaKind::Video))
        return;
    for (int row = 0; row < m_list->count(); ++row) {
        const PlaylistModel::Entry &entry = m_list->entries().at(row);
        if (entry.path != path || entry.part())
            continue;
        // 並びの中のものを開いたのなら、そこから続ける
        m_list->setCurrent(row);
        m_shuffle.start(QString::number(entry.id));
        if (song) {
            m_source = m_list;
            queueNext();
        } else {
            m_listed = m_list;
            m_listTab = currentId();
        }
        return;
    }
}

// 再生中のものだけが入った並びを、自分の並びにする。終わったら、足したものへ続く
void Session::ownList()
{
    if (std::exchange(m_own, true) || m_list->current() != 0)
        return;
    if (isVideo(m_tabs[m_current])) {
        m_listed = m_list;
        m_listTab = currentId();
    } else if (m_state.hasMusic) {
        if (m_source)
            m_source->setCurrent(-1);
        m_source = m_list;
        m_shuffle.start(musicKey());
        queueNext();
    }
}

void Session::addToList(const QStringList &songs)
{
    // 何も足していない間は、再生中のものだけが入っている。それをもう一度足した時は、
    // 2 つ並べずに、そのまま自分の並びにする
    QStringList fresh = songs;
    if (!m_own && m_list->count() == 1)
        fresh.removeAll(m_list->entries().constFirst().path);
    const int before = m_list->count();
    addSongs(m_list, fresh);
    if (m_list->count() > before || fresh.size() < songs.size())
        ownList();
    emit playbackChanged();
}

void Session::addUrlsToList(const QList<QUrl> &urls)
{
    reach(pathsOf(urls), [this](const QStringList &paths) { addToList(paths); });
}

void Session::playListRow(int row)
{
    if (row < 0 || row >= m_list->count())
        return;
    if (m_list->playableFrom(row, 1) != row) {
        setMessage(tr("見つかりません: %1").arg(m_list->entries().at(row).path));
        m_list->recheck();
        return;
    }
    setMessage({});
    ownList();
    m_shuffle.start(QString::number(m_list->entries().at(row).id));
    playFromList(m_list, row, 1, true, true);
}

void Session::removeFromList(int row)
{
    m_list->removeAt(row);
    if (m_list->count() == 0)
        clearList();
    emit playbackChanged();
}

void Session::clearList()
{
    m_own = false;
    leaveList(m_list);
    m_list->setCurrent(-1);
    followList();
    queueNext();
    emit playbackChanged();
}

// ---- 曲の並び

void Session::playRow(int row)
{
    PlaylistModel *list = playlist();
    if (!list || row < 0 || row >= list->count())
        return;
    if (list->playableFrom(row, 1) != row) {
        setMessage(tr("見つかりません: %1").arg(list->entries().at(row).path));
        list->recheck();
        return;
    }
    setMessage({});
    m_shuffle.start(QString::number(list->entries().at(row).id));
    playFromList(list, row, 1, true);
}

void Session::stepMusic(int step, bool onlyMusic)
{
    const Tab &tab = m_tabs[m_current];
    if (!onlyMusic && isVideo(tab) && (barIsVideo() || !tab.loaded)) { // 読み込みを待たずに続けて押しても進む
        if (listSteps()) {
            if (const int row = nextInList(m_listed, step); row >= 0)
                playFromList(m_listed, row, step, true, true);
        } else if (const QString next = nextClip(step); !next.isEmpty()) {
            openClip(next);
        }
        return;
    }
    if (!m_state.hasMusic)
        return;
    if (m_source) {
        if (const int row = nextInList(m_source, step); row >= 0)
            playFromList(m_source, row, step, true);
        return;
    }
    if (const qsizetype next = nextInQueue(step); next >= 0) {
        m_now = m_queue[next];
        startCurrentMusic(true);
    }
}

void Session::musicEnded()
{
    if (!m_state.musicPlaying)
        return;
    Event ended;
    ended.kind = Event::MusicEnded;
    if (!m_lyricMaker.path().isEmpty()) {
        // 作りかけの所を見失わないように、次へ進まない
    } else if (repeats("one") && Remote::there(m_now.path)) {
        startCurrentMusic(false);
        return;
    } else if (m_source) {
        // 鳴っていた曲が外されていたら、どこの次か分からないので止まる
        if (goesOn() || m_source == m_list) {
            const int row = m_source->current() < 0 && m_joined != m_source ? -1 : nextInList(m_source, 1);
            if (row >= 0 && isMovie(m_source, row))
                apply(ended, currentId(), currentId());
            if (row >= 0 && playFromList(m_source, row, 1, false))
                return;
        }
    } else if (goesOn()) {
        if (const qsizetype next = nextInQueue(1); next >= 0) {
            m_now = m_queue[next];
            startCurrentMusic(false);
            return;
        }
    }
    apply(ended, currentId(), currentId());
}

void Session::musicFailed(const QString &reason)
{
    if (Remote::direct(m_now.path))
        forgetPlace(Remote::withoutPassword(m_now.path));
    setMessage(tr("%1 を鳴らせませんでした（%2）").arg(musicTitle(), reason));
    musicEnded();
}

// ---- 再生のルール

bool Session::barIsVideo() const
{
    return m_state.stage == Stage::Video;
}

bool Session::keysAreVideo() const
{
    return m_state.stage == Stage::Video && !(m_state.videoEnded && m_state.musicPlaying);
}

void Session::toggle()
{
    Event event;
    event.kind = barIsVideo() ? Event::ToggleVideo : Event::ToggleMusic;
    apply(event, currentId(), currentId());
}

void Session::toggleMusic()
{
    Event event;
    event.kind = Event::ToggleMusic;
    apply(event, currentId(), currentId());
}

void Session::videoLoaded(int id, bool hasSound)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    Tab &tab = m_tabs[row];
    tab.loaded = true;
    tab.resting = false;
    tab.hasSound = hasSound;
    tab.ended = false;
    const bool hold = std::exchange(tab.hold, false);
    if (row != m_current && (m_shown.contains(id) || tab.apart)) {
        // となりの画面のもの。再生は、もう始まっている
        tab.playing = !hold;
        if (!hold) {
            Event event;
            event.kind = Event::PlayApart;
            event.hasSound = hasSound;
            tab.inBackground = true;
            apply(event, id, id);
        }
        return;
    }
    if (row != m_current && !tab.apart) {
        // 読み込んでいる間に、ほかのタブへ移っていた
        tab.playing = !hold;
        emit pauseVideo(id);
        restTabs();
        return;
    }
    Event event;
    if (hold) {
        event = arrival(tab, true);
    } else {
        event.kind = Event::OpenVideo;
        event.hasSound = hasSound;
    }
    apply(event, id, id);
    if (id == m_listTab && std::exchange(m_leavesMusic, false))
        m_state.musicHeld = false; // 同じ並びの前の曲には、戻らない
}

void Session::watched(const QString &path, double position, double duration)
{
    // ディスクはメニューから始まるので覚えない
    if (enabled("video.resume") && Media::kindOfName(path) != MediaKind::Disc && (Remote::direct(path) || QFileInfo(path).isFile()))
        m_watched.note(Remote::steady(path), position, duration);
}

double Session::resumeAt(const QString &path) const
{
    if (m_from >= 0)
        return m_from;
    return enabled("video.resume") ? m_watched.at(Remote::steady(path)) : 0;
}

void Session::videoEnded(int id)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    Tab &tab = m_tabs[row];
    const QString after = m_preferences.value(QStringLiteral("video.afterEnd")).toString();
    const bool live = row == m_current || tab.inBackground;
    if (live && m_listed && id == m_listTab && !repeats("one") && (m_listed->current() >= 0 || m_joined == m_listed)) {
        const int now = m_listed->current();
        const int next = nextInList(m_listed, 1);
        if (next == now) {
            emit playVideo(id);
            return;
        }
        if (next >= 0 && isMovie(m_listed, next)) {
            showListed(m_listed, next);
            return;
        }
        if (next >= 0) {
            // 次は曲。動画のために止めていた前の曲には、戻らない
            m_state.musicHeld = false;
            Event event;
            event.kind = row == m_current ? Event::VideoEnded : Event::BackgroundVideoEnded;
            const bool counted = row == m_current || tab.hasSound;
            if (row != m_current) {
                tab.ended = true;
                tab.playing = tab.inBackground = false;
            }
            if (counted)
                apply(event, id, id);
            playFromList(m_listed, next, 1, true, row == m_current);
            return;
        }
    } else if (live && (repeats("one") || (repeats("all") && row != m_current))) {
        emit playVideo(id); // 終わった所からの再生は、頭からになる
        return;
    } else if (row == m_current && (after == QLatin1String("next") || enabled("music.shuffle") || repeats("all"))) {
        const QString next = nextClip(1);
        if (next == tab.path || (next.isEmpty() && repeats("all"))) {
            emit playVideo(id);
            return;
        }
        if (!next.isEmpty()) {
            openClip(next);
            return;
        }
    }
    Event event;
    if (row == m_current) {
        event.kind = Event::VideoEnded;
    } else {
        tab.ended = true;
        tab.playing = false;
        if (!std::exchange(tab.inBackground, false) || !tab.hasSound)
            return;
        event.kind = Event::BackgroundVideoEnded;
    }
    apply(event, id, id);
}

void Session::videoFailed(int id, const QString &reason)
{
    const int row = rowOf(id);
    if (row < 0)
        return;
    setMessage(tr("%1 を開けませんでした（%2）").arg(titleOf(m_tabs[row]), reason));
    Tab &tab = m_tabs[row];
    tab.path.clear();
    tab.kind = MediaKind::Other;
    tab.loaded = false;
    tab.apart = false;
    touchTab(row);
    if (row == m_current) {
        apply(arrival(tab, true), id, id);
        changedStage();
    }
}

void Session::apply(const Event &event, int leaving, int entering)
{
    PlaybackPolicy::Settings settings;
    settings.keepBackgroundVideo = enabled("video.keepInBackground");
    settings.resumeMusicAfterVideo = enabled("music.resumeAfterVideo");
    const PlaybackPolicy::Decision decision = PlaybackPolicy::decide(m_state, event, settings);
    m_state = decision.state;

    for (Command command : decision.commands) {
        switch (command) {
        case Command::PauseVideo:
            emit pauseVideo(leaving);
            break;
        case Command::PlayVideo:
            emit playVideo(entering);
            break;
        case Command::PauseBackground: {
            QList<int> ids;
            for (Tab &tab : m_tabs) {
                if (tab.inBackground && tab.hasSound) {
                    tab.inBackground = false;
                    tab.playing = false;
                    ids << tab.id;
                }
            }
            for (int id : std::as_const(ids))
                emit pauseVideo(id);
            break;
        }
        case Command::PauseMusic:
            emit pauseMusic();
            break;
        case Command::ResumeMusic:
            emit resumeMusic();
            break;
        case Command::StartMusic:
            sendStart();
            break;
        }
    }
    emit playbackChanged();
}

// ---- 一覧として見せる

void Session::touchTab(int row)
{
    emit dataChanged(index(row), index(row));
    m_save.start();
}

void Session::changedStage()
{
    touchTab(m_current);
    emit stageChanged();
}

void Session::setMessage(const QString &message)
{
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}

int Session::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant Session::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Tab &tab = m_tabs[index.row()];
    switch (role) {
    case IdRole:
        return tab.id;
    case Qt::DisplayRole:
    case TitleRole:
        return titleOf(tab);
    case KindRole:
        return tab.path.isEmpty() ? QString() : isVideo(tab) ? QStringLiteral("video") : Media::kindName(tab.kind);
    case PathRole:
        return tab.path;
    case UrlRole:
        return tab.path.isEmpty() ? QUrl() : Remote::isAddress(tab.path) ? QUrl(tab.path) : QUrl::fromLocalFile(tab.path);
    case PlaylistRole:
        return QVariant::fromValue(tab.playlist);
    case SoundRole:
        return (tab.inBackground && tab.hasSound) || (m_state.musicPlaying && index.row() == musicRow());
    case ApartRole:
        return tab.apart;
    case SplitRole:
        return tab.split;
    case AreaRole:
        return areaOf(tab);
    case FirstRole: // 組の、並びの中での端
        return index.row() == 0 || !together(m_tabs[index.row() - 1], tab);
    case LastRole:
        return index.row() + 1 == count() || !together(m_tabs[index.row() + 1], tab);
    default:
        return {};
    }
}

QHash<int, QByteArray> Session::roleNames() const
{
    return {{IdRole, "tabId"},   {TitleRole, "title"},       {KindRole, "kind"},      {PathRole, "path"},
            {UrlRole, "url"},    {PlaylistRole, "playlist"}, {SoundRole, "sounding"}, {ApartRole, "apart"},
            {SplitRole, "split"}, {AreaRole, "area"}, {FirstRole, "first"}, {LastRole, "last"}};
}
