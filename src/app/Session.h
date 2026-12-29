#pragma once

#include <functional>

#include "ColorBook.h"
#include "EffectDeck.h"
#include "Enhancer.h"
#include "Equalizer.h"
#include "Leveler.h"
#include "LyricMaker.h"
#include "PhotoBatch.h"
#include "PhotoEditor.h"
#include "FolderModel.h"
#include "PlaybackPolicy.h"
#include "Preferences.h"
#include "SectionBook.h"
#include "Shuffle.h"
#include "SplitTree.h"
#include "Spread.h"
#include "SongDetails.h"
#include "SongEditor.h"
#include "SongJoiner.h"
#include "SongLibrary.h"
#include "TaskPool.h"
#include "TrackCache.h"
#include "WatchLog.h"

#include <QAbstractListModel>
#include <QHash>
#include <QTimer>
#include <QUrl>

#include <map>
#include <utility>

class PlaylistModel;

// タブの並びと、アプリ全体で 1 つの音楽。設計書 §4 のルールはここから使う。
// 再生そのものは行わず、「この動画を止めて」のように知らせるだけ。だから画面なしでテストできる
class Session : public QAbstractListModel
{
    Q_OBJECT
    Q_MOC_INCLUDE("PlaylistModel.h")
    Q_PROPERTY(int current READ current WRITE activate NOTIFY currentChanged)
    Q_PROPERTY(int currentId READ currentId NOTIFY currentChanged)
    Q_PROPERTY(int stripCount READ stripCount NOTIFY currentChanged) // 別の窓にあるものを除いたタブの数
    // 画面の分割。今のタブと一緒に出ている組の番号。分けていなければ 0
    Q_PROPERTY(int split READ split NOTIFY splitChanged)
    Q_PROPERTY(QRectF area READ area NOTIFY splitChanged) // 今のタブの所。全体を 1 とする
    Q_PROPERTY(QVariantList splitLines READ splitLines NOTIFY splitChanged) // 境目: [{area, down, part}]
    // 今のタブに出ているもの: "" / image / video / disc / audio / playlist / other
    Q_PROPERTY(QString kind READ kind NOTIFY stageChanged)
    Q_PROPERTY(QString path READ path NOTIFY stageChanged)
    Q_PROPERTY(QString title READ title NOTIFY stageChanged)
    Q_PROPERTY(bool packed READ packed NOTIFY stageChanged) // ZIP・CBZ の中の画像
    Q_PROPERTY(PlaylistModel *playlist READ playlist NOTIFY stageChanged)
    Q_PROPERTY(FolderModel *folder READ folder CONSTANT)
    Q_PROPERTY(Preferences *preferences READ preferences CONSTANT)
    Q_PROPERTY(QStringList places READ places NOTIFY placesChanged) // 前に開いた、ネットワークの場所
    Q_PROPERTY(PlaylistModel *list READ list CONSTANT)      // 今のプレイリスト
    Q_PROPERTY(PlaylistModel *shown READ shown NOTIFY shownChanged) // 一覧に中身を出している並び。list か、残したもの
    Q_PROPERTY(QVariantList kept READ playlists NOTIFY keptChanged) // 残したもの: [{name, path}]
    // シャッフルとリピート。開いている側にかかっている時だけ、入に見える（設計書 §4）
    Q_PROPERTY(bool listSide READ listSide WRITE setListSide NOTIFY modesChanged) // 一覧は、プレイリストの側を開いている
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY modesChanged)
    Q_PROPERTY(QString repeat READ repeat NOTIFY modesChanged) // off・all・one
    Q_PROPERTY(QString rangeName READ rangeName NOTIFY modesChanged) // 開いている側の範囲
    Q_PROPERTY(bool canStep READ canStep NOTIFY modesChanged) // 今の動画から、範囲の前後へ動ける
    Q_PROPERTY(bool listOwn READ listOwn NOTIFY playbackChanged)   // 自分で足した並びになっている
    Q_PROPERTY(bool listSteps READ listSteps NOTIFY playbackChanged) // 今の動画から、並びの前後へ動ける
    Q_PROPERTY(SongDetails *song READ song CONSTANT)
    Q_PROPERTY(Equalizer *equalizer READ equalizer CONSTANT)
    Q_PROPERTY(Leveler *levels READ levels CONSTANT)
    Q_PROPERTY(EffectDeck *effects READ effects CONSTANT)
    Q_PROPERTY(bool aiRests READ aiRests NOTIFY aiRestsChanged) // 電池で動いているので、AI を休ませている
    Q_PROPERTY(Enhancer *enhancer READ enhancer CONSTANT)
    Q_PROPERTY(ColorBook *colors READ colors CONSTANT)
    Q_PROPERTY(SongLibrary *library READ library CONSTANT)
    Q_PROPERTY(LyricMaker *lyricMaker READ lyricMaker CONSTANT)
    Q_PROPERTY(SongEditor *songEditor READ songEditor CONSTANT)
    Q_PROPERTY(SongJoiner *songJoiner READ songJoiner CONSTANT)
    Q_PROPERTY(PhotoBatch *photoBatch READ photoBatch CONSTANT)
    Q_PROPERTY(PhotoEditor *photo READ photo CONSTANT)
    Q_PROPERTY(SectionBook *sections READ sections CONSTANT)
    Q_PROPERTY(bool hasMusic READ hasMusic NOTIFY playbackChanged)
    Q_PROPERTY(bool musicPlaying READ musicPlaying NOTIFY playbackChanged)
    Q_PROPERTY(QString musicPath READ musicPath NOTIFY playbackChanged)
    Q_PROPERTY(QString musicSong READ musicSong NOTIFY playbackChanged) // 曲の名前（M3u::Entry::key）
    Q_PROPERTY(QString musicTitle READ musicTitle NOTIFY playbackChanged)
    Q_PROPERTY(QString musicArtist READ musicArtist NOTIFY playbackChanged)
    Q_PROPERTY(double musicStart READ musicStart NOTIFY playbackChanged) // 1 つのファイルを分けた曲の、ファイルの中での範囲（秒）
    Q_PROPERTY(double musicEnd READ musicEnd NOTIFY playbackChanged)
    // 下の帯が動画を操作しているか。偽なら音楽
    Q_PROPERTY(bool barIsVideo READ barIsVideo NOTIFY playbackChanged)
    // メディアキーが動かすのは動画か。見終わった動画のタブで音楽が鳴っている時は、音楽
    Q_PROPERTY(bool keysAreVideo READ keysAreVideo NOTIFY playbackChanged)
    Q_PROPERTY(QString message READ message WRITE setMessage NOTIFY messageChanged)
    // これから変換する曲と変換中の曲の数。閉じる前の確認に使う
    Q_PROPERTY(int converting READ converting NOTIFY convertingChanged)
    Q_PROPERTY(QString playlistHome READ playlistHome CONSTANT)

public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, KindRole, PathRole, UrlRole, PlaylistRole, SoundRole, ApartRole, SplitRole, AreaRole, FirstRole, LastRole };

    // dataDir はプレイリストと曲の記録の置き場。空ならいつもの場所
    explicit Session(QObject *parent = nullptr, const QString &dataDir = {});
    ~Session() override;

    int count() const { return int(m_tabs.size()); }
    int stripCount() const;
    int current() const { return m_current; }
    int currentId() const { return m_tabs[m_current].id; }
    int split() const { return m_tabs[m_current].split; }
    QRectF area() const { return areaOf(m_tabs[m_current]); }
    QVariantList splitLines() const;
    QString kind() const;
    QString path() const { return m_tabs[m_current].path; }
    QString title() const { return titleOf(m_tabs[m_current]); }
    bool packed() const;
    PlaylistModel *playlist() const { return m_tabs[m_current].playlist; }
    FolderModel *folder() { return &m_folder; }
    PlaylistModel *list() const { return m_list; }
    PlaylistModel *shown() const { return m_shownList; }
    bool listSide() const { return m_listSide; }
    void setListSide(bool on);
    bool shuffle() const { return rangeHere() && enabled("music.shuffle"); }
    QString repeat() const;
    QString rangeName() const;
    bool canStep() const { return listSteps() || (isVideo(m_tabs[m_current]) && clips().size() > 1); }
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void cycleRepeat(); // 全体 → この 1 つ → 切
    // NAS などを、フォルダとしてつなぐ係。結果は、見える場所か、だめだった訳
    using Connector = std::function<void(const QString &url, const std::function<void(const QString &local, const QString &error)> &done)>;
    static void setConnector(const Connector &connector);
    QStringList places() const { return m_places; }
    Q_INVOKABLE bool openPlace(const QString &written); // 書き方がおかしければ偽
    Q_INVOKABLE void forgetPlace(const QString &place);
    Q_INVOKABLE static bool isAway(const QString &path);
    bool listOwn() const { return m_own; }
    bool listSteps() const;
    Preferences *preferences() { return &m_preferences; }
    SongDetails *song() { return &m_song; }
    Equalizer *equalizer() { return &m_equalizer; }
    Leveler *levels() { return &m_levels; }
    // 今鳴っているもの（動画か曲）の大きさ。中身は Leveler::seen
    Q_INVOKABLE QVariantMap levelOf(bool video) const;
    EffectDeck *effects() { return &m_effects; }
    bool aiRests() const { return m_aiRests; }
    // 画像の先読みに使っている量と上限を、1 文で
    Q_INVOKABLE QString pictureMemory() const;
    Enhancer *enhancer() { return &Enhancer::shared(); }
    ColorBook *colors() { return &m_colors; }
    SongLibrary *library() { return &m_library; }
    // song を鳴らし、その後は songs の並びで続ける。どちらも曲の名前（M3u::Entry::key）
    Q_INVOKABLE void playSongs(const QStringList &songs, const QString &song);
    LyricMaker *lyricMaker() { return &m_lyricMaker; }
    SongEditor *songEditor() { return &m_songEditor; }
    SongJoiner *songJoiner() { return &m_songJoiner; }
    // 今の曲の歌詞作りを始める。できなければ message で知らせる
    Q_INVOKABLE void makeLyrics();
    Q_INVOKABLE void editSong(); // 今の曲を編集する
    Q_INVOKABLE void joinSongs(PlaylistModel *list); // 並びの曲を 1 つにつなぐ
    PhotoBatch *photoBatch() { return &m_photoBatch; }
    // 今の一覧の画像。ZIP・CBZ の中のものは、書き出し元にできないので入れない
    Q_INVOKABLE QStringList images() const { return m_folder.shown(MediaKind::Image); }
    PhotoEditor *photo() { return &m_photo; }
    SectionBook *sections() { return &m_sections; }
    bool hasMusic() const { return m_state.hasMusic; }
    bool musicPlaying() const { return m_state.musicPlaying; }
    QString musicPath() const { return m_now.path; }
    QString musicSong() const { return m_now.key(); }
    QString musicTitle() const;
    QString musicArtist() const;
    double musicStart() const { return m_now.start; }
    double musicEnd() const { return m_now.end; }
    bool barIsVideo() const;
    bool keysAreVideo() const;
    Q_INVOKABLE void parkAt(double seconds) { m_parkedAt = seconds; }
    Q_INVOKABLE void showMusic(); // 音楽のタブへ移る
    Q_INVOKABLE int musicId() const { return musicRow() < 0 ? 0 : m_tabs[musicRow()].id; }
    QString message() const { return m_message; }
    int converting() const;
    QString playlistHome() const { return m_home; }
    const PlaybackPolicy::State &state() const { return m_state; }

    // 起動した時に 1 度だけ。前のタブを戻し、渡されたものを開く
    Q_INVOKABLE void restore(const QStringList &paths);
    Q_INVOKABLE void save();

    Q_INVOKABLE void open(const QString &path, bool newTab = false);
    // 1 つなら今のタブで、複数なら 1 つずつ別のタブで開く
    Q_INVOKABLE void openUrls(const QList<QUrl> &urls, bool newTab = false);
    // モニターの色のファイルを使う。使えなければ message で知らせて、前のままにする。空ならやめる
    Q_INVOKABLE void useScreenProfile(const QUrl &file);
    Q_INVOKABLE static bool goodProfile(const QString &path);
    Q_INVOKABLE static bool isSubtitle(const QUrl &url);
    Q_INVOKABLE void showFolder(const QString &path);
    // 動けなければ偽。下へは、上がって来た所へ戻る。無ければ、開いているファイルのある方へ
    Q_INVOKABLE bool showParentFolder();
    Q_INVOKABLE bool showChildFolder();
    // 同じフォルダの次・前。onlyImages なら画像だけ。2 枚を並べている時は 2 枚ずつ進み、single なら 1 枚だけずらす
    Q_INVOKABLE void openNeighbor(int step, bool onlyImages = false, bool single = false);
    // path を見ている時に、一度に出すもの。2 枚を並べる設定なら、次の画像とつないだ名前になる
    Q_INVOKABLE QString pageOf(const QString &path) const;

    // スライドショー。startSlides で今の画像から始め、stepSlide で 1 枚進む。もう無ければ偽
    // 今の画像の前後を、先に読んでおく。画像を見ていなければ、読んだ分を捨てる
    Q_INVOKABLE void readAhead();
    // 今の画像と前後を、AI で描き直しておく。room は画像を収める所の、画面の点の数。空ならやめる
    Q_INVOKABLE void enhance(const QSizeF &room);
    Q_INVOKABLE void startSlides();
    Q_INVOKABLE bool stepSlide();

    Q_INVOKABLE void newTab();
    Q_INVOKABLE void close(int index);
    Q_INVOKABLE bool holdsMusic(int index) const; // このタブを閉じると、音楽が終わる
    Q_INVOKABLE void reopen();
    Q_INVOKABLE void activate(int index);
    Q_INVOKABLE void activateId(int id) { activate(rowOf(id)); }
    Q_INVOKABLE void activateNext(int step);
    Q_INVOKABLE void moveTab(int from, int to);
    // 並べている組のタブを、隣どうしに集める。id を渡すと、組ごとそのタブの所へ移る
    Q_INVOKABLE void gather(int id = 0);

    // 別の窓。タブとしては残り、画面だけがよその窓へ移る。今のタブには、別の窓のものは選ばれない
    Q_INVOKABLE void detach(); // 今のタブを別の窓へ
    Q_INVOKABLE void attach(int id); // タブへ戻して、今のタブにする
    Q_INVOKABLE void closeApart(int id) { close(rowOf(id)); }
    // 別に動いている lvxtn の窓との、タブの受け渡し。extra は画面側だけが知っていること（再生位置など）
    Q_INVOKABLE QString pack(int id, const QVariantMap &extra = {});
    Q_INVOKABLE int unpack(const QString &packed); // 開いたタブの番号。開けなければ 0
    Q_INVOKABLE void letGo(int id); // 向こうで開いた。こちらからは無くす
    Q_INVOKABLE void toggleApart(int id); // 別の窓の動画を再生・一時停止
    Q_INVOKABLE void stepApart(int id, int step); // 別の窓の画像を、同じフォルダの前後へ

    // 画面の分割。タブとしては残り、同じ組のものが一緒に見える。side は SplitTree::Side
    // id のタブを、target のタブの side の側へ並べる。target が 0 なら、となりのタブ。無ければ空のタブを作る
    Q_INVOKABLE void splitTabs(int id, int target, int side);
    Q_INVOKABLE void splitNext(bool down); // 今のタブと、右のタブ
    Q_INVOKABLE void splitTurn();
    Q_INVOKABLE void splitLeave();
    Q_INVOKABLE void splitEnd();
    Q_INVOKABLE void focusToward(int side);
    Q_INVOKABLE void setSplitPart(int line, double part);

    // songs は曲の名前（M3u::Entry::key）か、曲・フォルダの場所
    Q_INVOKABLE void newPlaylist(const QStringList &songs = {});
    Q_INVOKABLE void addToPlaylist(const QString &playlist, const QStringList &songs);
    // 置き場にあるプレイリスト: [{name, path}]
    Q_INVOKABLE QVariantList playlists() const;
    Q_INVOKABLE void playRow(int row);

    // 今のプレイリスト。何も足していなければ、再生中のものだけが入っている
    Q_INVOKABLE void addToList(const QStringList &songs);
    Q_INVOKABLE void addUrlsToList(const QList<QUrl> &urls);
    Q_INVOKABLE void playListRow(int row);
    Q_INVOKABLE void removeFromList(int row);
    Q_INVOKABLE void clearList();

    // 残したプレイリスト。file が空なら、今のプレイリスト
    Q_INVOKABLE void showKept(const QString &file);
    Q_INVOKABLE QString createKept(const QString &name, const QStringList &songs = {}); // 作ったファイル。できなければ空
    Q_INVOKABLE bool keepList(const QString &name); // 今のプレイリストを、名前を付けて残す
    Q_INVOKABLE bool renameKept(const QString &file, const QString &name);
    Q_INVOKABLE bool deleteKept(const QString &file); // ゴミ箱へ
    // 一覧に出している並びへの操作
    Q_INVOKABLE void playShownRow(int row);
    Q_INVOKABLE void addUrlsToShown(const QList<QUrl> &urls);
    Q_INVOKABLE void removeFromShown(int row);

    // 帯に出ているものを再生・一時停止
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void toggleMusic();
    // onlyMusic なら、動画を見ていても音楽の方を動かす
    Q_INVOKABLE void stepMusic(int step, bool onlyMusic = false);

    // 再生側からの知らせ
    Q_INVOKABLE void videoLoaded(int id, bool hasSound);
    // どこまで見たか（秒）
    Q_INVOKABLE void watched(const QString &path, double position, double duration);
    Q_INVOKABLE double resumeAt(const QString &path) const;
    Q_INVOKABLE void videoEnded(int id);
    Q_INVOKABLE void videoFailed(int id, const QString &reason);
    Q_INVOKABLE void musicEnded();
    // 今の曲の終わりに、次の曲を重ねてよいか
    Q_INVOKABLE bool canOverlap() const { return m_overlaps; }
    Q_INVOKABLE void musicFailed(const QString &reason);

    void setMessage(const QString &message);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void placesChanged();
    void currentChanged();
    void splitChanged();
    void stageChanged();
    void playbackChanged();
    void messageChanged();
    void convertingChanged();
    void shownChanged();
    void keptChanged();
    void modesChanged();
    void aiRestsChanged();

    // 再生側への頼みごと。id はタブの番号
    void loadVideo(int id, const QString &path, bool paused);
    void playVideo(int id);
    void pauseVideo(int id);
    void restVideo(int id); // しばらく見ていない。メモリを空ける
    // start と end は、ファイルの一部だけを鳴らす時の範囲（秒）。end が 0 なら最後まで
    // from は、その曲の途中から始める時の秒
    void startMusic(const QString &path, double gain, double start, double end, double from);
    // この曲が終わったら、間をあけずに続ける曲。空なら無し
    void queueMusic(const QString &path, double gain, double start, double end);
    void resumeMusic();
    void pauseMusic();
    void songParking(); // 今の位置を parkAt で教えてもらう
    void musicGainChanged(double gain);

private:
    struct Tab {
        int id = 0;
        QString path;
        MediaKind kind = MediaKind::Other;
        QString folder;
        PlaylistModel *playlist = nullptr;
        bool loaded = false;   // 動画を読み込んだ
        bool hold = false;     // 読み込んでも止めておく（前回のタブを戻した時）
        bool hasSound = false;
        bool playing = false;  // 離れた時に再生中だった
        bool inBackground = false; // 裏か別の窓で再生を続けている。別の窓のものは、途中で止めただけなら真のまま
        bool ended = false;
        int seen = 0;          // 見た順。大きいほど最近
        bool resting = false;  // メモリを空けてある
        bool apart = false;    // 別の窓に出ている
        int split = 0;         // 一緒に並べている組。m_splits の番号
        // 曲のタブで、ほかの曲のタブが鳴っている間に覚えておくもの
        QList<M3u::Entry> songs;
        M3u::Entry song;
        QString songTitle;
        double songAt = 0;
    };
    static bool isVideo(const Tab &tab);
    static PlaybackPolicy::Stage stageOf(const Tab &tab);
    QString titleOf(const Tab &tab) const;
    int songRow() const;  // 今の音楽を受け持つ曲のタブ。無ければ -1
    int musicRow() const; // 今の音楽の居場所。曲のタブか、鳴らしている並びのプレイリスト。無ければ -1
    void placeSong(bool go); // 今の曲を、音楽のタブに出す。go ならそこへ移る
    void endMusic();
    QList<M3u::Entry> songsNow() const; // 今の曲が入っている並び
    void parkSong();        // 今の曲のタブを、待たせる
    void wakeSong(bool plays); // 待たせていた今のタブの曲を、続きから
    int m_songTab = 0;
    double m_parkedAt = 0;
    void openAll(const QStringList &paths, bool newTab);
    int insertTab(); // 今のタブの次に、空のタブを足す
    int rowOf(int id) const;
    ReadAhead::Settings aheadSettings() const;
    void checkPower();
    Spread spread() const;
    // 先読みと高画質化に渡す並び。files の now 番目のまわりを、一度に出す分ごとにまとめる
    std::pair<QStringList, int> pagesAround(const QStringList &files, int now) const;
    int besideRow(int row) const; // 隣のタブ。別の窓のものは飛ばす。無ければ -1
    Tab makeTab();
    void put(const QString &path, MediaKind kind);
    void apply(const PlaybackPolicy::Event &event, int leaving, int entering);
    void leaveCurrent(const Tab &entering);
    static bool together(const Tab &a, const Tab &b) { return a.split != 0 && a.split == b.split; }
    QRectF areaOf(const Tab &tab) const;
    int loneRow(int row) const; // となりの、どの組にも入っていないタブ。右を先に探す。無ければ -1
    void takeOut(int id);
    void regroup(); // 組の形が変わった
    int addEmpty(int row); // row の次に空のタブを足す
    bool full(int split);  // もう並べられない。message で知らせる
    void reveal(int id);
    void conceal(int id);
    PlaybackPolicy::Event arrival(const Tab &tab, bool closing) const;
    void arrive(bool closing, int leaving);
    void touchTab(int row);
    void restTabs();
    void changedStage();
    PlaylistModel *playlistAt(const QString &file);
    void openSong(const M3u::Entry &song, const QList<M3u::Entry> &all, bool inNewTab = false);
    qsizetype queued(const QString &key) const; // 曲の列の何番目か。無ければ -1
    void addSongs(PlaylistModel *list, const QStringList &songs);
    using Reached = std::function<void(const QStringList &paths)>;
    void reach(const QStringList &paths, const Reached &then); // つなぐものをつないで、見える場所に替えてから続ける
    void rememberPlace(const QString &place);
    QStringList shuffleKeys(const PlaylistModel *list) const;
    static int rowOfKey(const PlaylistModel *list, const QString &key);
    PlaylistModel *sideList() const;  // 開いている側の並び。フォルダの側なら無し
    PlaylistModel *rangeList() const; // 今鳴らしている範囲の並び。フォルダなら無し
    bool rangeHere() const;
    void moveRange(); // 今のものはそのまま、次からは開いている側へ
    void startShuffle();
    void leaveList(PlaylistModel *list); // その並びから鳴らすのをやめる。今の曲は続く
    bool repeats(const char *how) const { return m_preferences.value(QStringLiteral("play.repeat")).toString() == QLatin1String(how); }
    qsizetype nextInQueue(int step);  // フォルダの側の nextInList
    QStringList clips() const;        // 今の動画と同じフォルダの動画
    QString nextClip(int step);
    void openClip(const QString &path);
    int nextInList(PlaylistModel *list, int step); // リピートなら端で折り返す。無ければ -1
    // go なら、その曲のタブへ移る
    bool playFromList(PlaylistModel *list, int row, int step, bool byUser, bool go = false);
    void showListed(PlaylistModel *list, int row); // 並びの動画を画面に出す
    void openedOutside(const QString &path, MediaKind kind); // 並びからではなく、直に開いた
    void followList();
    void ownList();
    static bool isMovie(const PlaylistModel *list, int row);
    void watchList(PlaylistModel *list);
    bool goesOn() const; // 曲が終わったら、次の曲へ進む
    void queueNext();
    bool m_overlaps = false;
    QString musicKey() const; // シャッフルが曲を見分ける名前
    void startCurrentMusic(bool byUser, bool go = false);
    double currentGain();
    double levelled(double gain, const M3u::Entry &song); // 差をなくす設定なら、そちらの量
    void sendStart();

    bool enabled(const char *key) const { return m_preferences.value(QString::fromLatin1(key)).toBool(); }

    QString m_home;
    Preferences m_preferences;
    Equalizer m_equalizer{&m_preferences};
    EffectDeck m_effects{&m_preferences};
    TaskPool m_pool;
    TrackCache m_cache;
    Leveler m_levels{&m_cache};
    WatchLog m_watched;
    SectionBook m_sections;
    QString m_readFrom; // 前に見ていた画像。めくる向きを知るため
    int m_readWay = 1;
    bool m_aiRests = false;
    QTimer m_power;
    ColorBook m_colors;
    PhotoEditor m_photo;
    PhotoBatch m_photoBatch;
    LyricMaker m_lyricMaker;
    SongEditor m_songEditor;
    SongJoiner m_songJoiner;
    SongLibrary m_library;
    FolderModel m_folder;
    QList<Tab> m_tabs;
    int m_current = 0;
    int m_nextId = 1;
    int m_seen = 0;
    QList<Tab> m_closed;
    std::map<int, SplitTree> m_splits;
    int m_nextSplit = 1;
    QList<int> m_shown; // 今のタブと一緒に見えているタブの番号
    PlaybackPolicy::State m_state;

    // 鳴らす順番。プレイリストからならその並び、フォルダからなら曲の一覧
    PlaylistModel *m_source = nullptr;
    PlaylistModel *m_list = nullptr;   // 今のプレイリスト
    QStringList m_places;
    QStringList m_climbed; // 上がって来たフォルダ。最後が、いちばん近い
    int m_reaching = 0; // つなぐのを待つ間に、別のものを頼まれたら、前の分は捨てる
    bool m_own = false;
    PlaylistModel *m_shownList = nullptr;
    PlaylistModel *m_joined = nullptr; // 次から、この並びの頭へ入る。今の曲は、並びに無い
    bool m_listSide = false;
    mutable QStringList m_clipFiles;
    Shuffle m_clipOrder;
    PlaylistModel *m_listed = nullptr; // 画面の動画が、どの並びのものか
    int m_listTab = 0;                 // その動画のタブ
    bool m_listing = false;            // 並びから開いている途中
    bool m_leavesMusic = false;        // 並びの中で曲から動画へ移った。終わっても、その曲には戻らない
    QList<M3u::Entry> m_queue;
    M3u::Entry m_now; // 鳴っている曲
    Shuffle m_shuffle;
    Shuffle m_slides;
    SongDetails m_song;

    QList<PlaylistModel *> m_playlists; // 一度開いたもの。閉じても、鳴らす・変換するために残す
    QString m_message;
    QTimer m_save;
    double m_from = -1;  // 受け取ったタブを開いている間の、始める位置。負なら無し
    bool m_hold = false; // 受け取った動画は、止まっていた
    bool m_restored = false;
};
