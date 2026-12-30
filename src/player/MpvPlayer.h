#pragma once

#include "MpvCore.h"
#include "Sections.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QPointF>
#include <QSize>
#include <QSizeF>
#include <QtQml/qqmlregistration.h>

struct mpv_event_property;
struct mpv_node;

// 動画 1 本（またはディスク 1 枚）の再生。
class MpvPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY endedChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool disc READ disc NOTIFY discChanged)
    Q_PROPERTY(bool discMenu READ discMenu NOTIFY discMenuChanged)
    Q_PROPERTY(QSizeF videoSize READ videoSize NOTIFY videoSizeChanged) // 縦横比を直した後の大きさ
    // 選べる音声と字幕: [{value, label}]。value は番号で、0 は「無し」
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList subtitles READ subtitles NOTIFY tracksChanged)
    Q_PROPERTY(int audioTrack READ audioTrack NOTIFY tracksChanged)
    Q_PROPERTY(int subtitle READ subtitle NOTIFY tracksChanged)
    Q_PROPERTY(int secondSubtitle READ secondSubtitle NOTIFY tracksChanged) // 上に出す、2 つ目の字幕
    // 区切り: [{start, title}]。section は今いる番号で、最初の区切りより前なら -1
    Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)
    // 今の区切りの元: file（動画の中）/ own（手で直した）/ found（自動で見つけた）/ 空（無い）
    Q_PROPERTY(QString sectionOrigin READ sectionOrigin NOTIFY sectionsChanged)
    Q_PROPERTY(int section READ section NOTIFY sectionChanged)
    // 繰り返す範囲（秒）。決めていなければ -1。loopStart だけなら、終わりを決めるのを待っている
    Q_PROPERTY(double loopStart READ loopStart NOTIFY loopChanged)
    Q_PROPERTY(double loopEnd READ loopEnd NOTIFY loopChanged)
    Q_PROPERTY(bool loopingSection READ loopingSection NOTIFY loopChanged)
    Q_PROPERTY(double audioDelay READ audioDelay NOTIFY delaysChanged)
    Q_PROPERTY(double subtitleDelay READ subtitleDelay NOTIFY delaysChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    // ネットワーク上のもの: 確保してある所の終わり（秒。手元のものなら 0）と、足りなくなって待っているか
    Q_PROPERTY(double ahead READ ahead NOTIFY aheadChanged)
    Q_PROPERTY(bool waiting READ waiting NOTIFY waitingChanged)
    Q_PROPERTY(int waitingPercent READ waitingPercent NOTIFY waitingChanged)
    Q_PROPERTY(bool relinking READ relinking NOTIFY waitingChanged) // 切れたので、つなぎ直している
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString decoder READ decoder NOTIFY decoderChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit MpvPlayer(QObject *parent = nullptr, bool audioOnly = false);
    ~MpvPlayer() override;

    std::shared_ptr<MpvCore> core() const { return m_core; }

    double ahead() const { return m_ahead; }
    bool waiting() const { return m_waiting; }
    int waitingPercent() const { return m_waitingPercent; }
    bool relinking() const { return m_lostTries > 0; }
    // 今の位置から全体の percent % 先までを、megabytes を超えない分だけ確保する。0 なら、空いている分から決める
    Q_INVOKABLE void setAhead(int percent, int megabytes);

    bool loaded() const { return m_loaded; }
    bool paused() const { return m_paused; }
    bool ended() const { return m_ended; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    double volume() const { return m_volume; }
    bool disc() const { return m_disc; }
    bool discMenu() const { return m_discMenu; }
    QSizeF videoSize() const { return m_videoSize; }
    QVariantList audioTracks() const { return m_audioTracks; }
    QVariantList subtitles() const { return m_subtitles; }
    int audioTrack() const { return m_audioTrack; }
    int subtitle() const { return m_subtitle; }
    int secondSubtitle() const { return m_secondSubtitle; }
    QVariantList sections() const { return m_sectionRows; }
    QString sectionOrigin() const { return m_sectionOrigin; }
    int section() const { return m_section; }
    double loopStart() const { return m_loopStart; }
    double loopEnd() const { return m_loopEnd; }
    bool loopingSection() const { return m_loopingSection; }
    double audioDelay() const { return m_audioDelay; }
    double subtitleDelay() const { return m_subtitleDelay; }
    double speed() const { return m_speed; }
    QString name() const { return m_name; }
    QString decoder() const { return m_decoder; }
    QString error() const { return m_error; }

    void setVolume(double volume);

    // gain は音量揃えで動かす量（dB）。この 1 本にだけ効く
    Q_INVOKABLE void openPath(const QString &path, bool paused = false, double gain = 0, double start = 0);
    // 終わったら間をあけずに続けるもの。空なら取り消す。続いた時は advanced を出す
    Q_INVOKABLE void queuePath(const QString &path, double gain = 0, double start = 0, double end = 0);
    // ファイルの一部だけを、1 曲として鳴らす。位置と長さは、その曲の頭から数える。end が 0 なら最後まで
    Q_INVOKABLE void openPart(const QString &path, double gain, double start, double end, double from = 0);
    Q_INVOKABLE void setGain(double gain); // 少しずつ動かす
    // 上げる曲で音が割れないように、音の道の最後に頭を抑える部品を挟む
    Q_INVOKABLE void setLeveling(bool on);
    // 終わりの何秒を、次の曲と重ねるか。その時が来ると overlapDue が出る。
    // 重ねてよければ overlapNext を呼んでから、次の曲を開く
    Q_INVOKABLE void setOverlap(double seconds) { m_overlap = seconds; }
    Q_INVOKABLE void overlapNext(bool on) { m_overlapNext = on; }
    // 帯ごとの量（dB）。空なら切。鳴っている途中で替えても、音は途切れない
    Q_INVOKABLE void setEqualizer(const QVariantList &gains, double headroom);
    // 選べる音の出口: [{value, label}]。調べるのに少しかかるので、要る時だけ呼ぶ
    Q_INVOKABLE QVariantList audioDevices() const;
    Q_INVOKABLE void setAudioDevice(const QString &name); // auto なら、おまかせ
    // ほかのアプリと混ぜずに出す。出口を持てるのは一度に 1 つだけなので、鳴らす時は holdSound(true)、
    // 譲る時は holdSound(false) を呼ぶ。持っていない間は、音を出さずに同じように進む
    Q_INVOKABLE void setExclusive(bool on);
    Q_INVOKABLE void holdSound(bool hold);
    Q_INVOKABLE void setHardware(bool on); // GPU で再生する
    // 見えない間、読んだ動画と復号の部品を手放す。位置・字幕・区切りなどの値は残り、loaded も真のまま。
    // wake か play で、同じ所から続けられる。ディスクはメニューの途中へ戻れないので、手放さない
    Q_INVOKABLE void rest();
    Q_INVOKABLE void reread(); // ネットワーク上のものを、同じ所から読み直す
    Q_INVOKABLE void wake();
    // 映像をよその窓へ移す直前に呼ぶ。描く相手が替わるので、一度手放し、移った先の準備ができたら同じ所から続ける
    Q_INVOKABLE void changeScreen();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void seekTo(double seconds);
    Q_INVOKABLE void seekBy(double seconds);
    // 前後の区切りへ。飛んだ先の番号を返す。行き先が無ければ何もせず -1
    Q_INVOKABLE int stepSection(int count);
    Q_INVOKABLE void goToSection(int index);
    // 動画の外で覚えていた区切り。own なら動画の中のものより優先し、found なら中に無い時だけ使う
    Q_INVOKABLE void giveSections(const QVariantList &sections, const QString &origin);
    // 手で直す。直すと sectionsEdited が来る。addSection は今の位置へ足し、近くにもうあれば -1
    Q_INVOKABLE int addSection();
    Q_INVOKABLE void removeSection(int index);
    Q_INVOKABLE void renameSection(int index, const QString &title);
    // 今の区切りを繰り返す。区切りを移ると、移った先を繰り返す。区切りが無ければ偽
    Q_INVOKABLE bool loopSection();
    // 今の位置を、1 回目は始め、2 回目は終わりにする。近すぎて繰り返せなければ偽
    Q_INVOKABLE bool markLoop();
    // 繰り返す所の始めと終わりを、別々に今の位置で決める。始めが無ければ頭から
    Q_INVOKABLE void loopFromHere();
    Q_INVOKABLE bool loopToHere(); // 始めに近すぎる時は偽
    Q_INVOKABLE void stopLoop();
    // up / down / left / right / select / menu / prev
    Q_INVOKABLE void discCommand(const QString &action);
    // 元の絵の位置（0〜1）をディスクのメニューへ伝える。絵の外なら何もしない
    Q_INVOKABLE void discPointer(QPointF source, bool click);
    // 見せ方。値は ImageState のもの。反転は、こちらで回す前の絵にかける
    Q_INVOKABLE void setLook(double zoom, QPointF panPart, int rotation, bool flipH, bool flipV);
    Q_INVOKABLE void setAspect(const QString &aspect); // "16:9" など。空なら元のまま
    Q_INVOKABLE void setSpeed(double speed);
    // what は audio / subtitle / second。0 で切る
    Q_INVOKABLE void selectTrack(const QString &what, int number);
    Q_INVOKABLE bool addSubtitle(const QUrl &file);
    // 正の数で、遅らせて出す
    Q_INVOKABLE void setAudioDelay(double seconds);
    Q_INVOKABLE void setSubtitleDelay(double seconds);
    Q_INVOKABLE void setSubtitleStyle(double scale, int position); // position は上から何 % か
    Q_INVOKABLE void setSubtitleFont(const QString &family); // 空なら、おまかせ
    // 今この瞬間の位置。position は少し前の値のことがある
    Q_INVOKABLE double exactPosition() const;
    Q_INVOKABLE void setKeepPitch(bool keep);
    Q_INVOKABLE void setEnhance(bool on); // 大きくする時に、輪郭を整える
    // AI で細かく描き直す。kind は film か anime、空ならしない。level は UpscalePlan のもの
    Q_INVOKABLE void setUpscaler(const QString &kind, int level);
    Q_INVOKABLE void setDeband(const QString &strength); // 色の段をならす強さ。off / soft / strong
    Q_INVOKABLE void setToneMapping(const QString &method); // HDR をふつうの明るさに直す方法。名前は libmpv のもの
    Q_INVOKABLE void setSubtitleEncoding(const QString &encoding); // 空なら自動
    Q_INVOKABLE void stepFrame(int direction); // 止まっている時に使う
    // 字幕も回転も無い、元の絵のまま保存する。終わると snapped が来る
    Q_INVOKABLE void snapshot(const QString &path);

signals:
    // 開き終わった。音の無い動画なら hasSound は偽
    void opened(bool hasSound);
    void soundBusy(); // 混ぜずに出したいが、出口が空いていない
    void failed(const QString &reason);
    void overlapDue();
    void upscalerTooSlow(); // AI をかけていて、コマ落ちが続いている
    void dropping();        // 見て分かるほどコマ落ちした。続く間は 3 秒ごとに来る
    // 先に渡しておいた次のものへ、自分で進んだ
    void advanced();
    void loadedChanged();
    void pausedChanged();
    void endedChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void discChanged();
    void discMenuChanged();
    void videoSizeChanged();
    void speedChanged();
    void tracksChanged();
    void sectionsChanged();
    void sectionChanged();
    void sectionsEdited(const QVariantList &sections);
    void loopChanged();
    void delaysChanged();
    void snapped(const QString &path, bool ok);
    void nameChanged();
    void aheadChanged();
    void waitingChanged();
    void decoderChanged();
    void errorChanged();

private slots:
    void processEvents();
    void rendererReady();
    void lightenDrawing();
    void rendererFailed(const QString &reason);

private:
    void command(const QList<QByteArray> &arguments, uint64_t mark = 0);
    // 頼んだ所へ着くか。Wide は、手前から読んで合わせている
    enum class Landing { Trusted, Wide, GivenUp };
    void seek(double to, const char *how);
    void setLanding(Landing landing);
    void checkLanding();
    void setFlag(const char *property, bool value);
    void setError(const QString &error);
    void watchSpeed();
    void countDropped(qint64 dropped);
    void ask(const char *name, int format, uint64_t what); // 値を聞く。返事は後で answered に来る
    void answered(uint64_t mark, const mpv_event_property *value);
    void load(const QString &target, const QString &discDevice, bool paused, double gain, double start = 0);
    QByteArray equalizerChain(const QList<double> &gains, double headroom) const;
    void shapeSound();
    void observe();
    void swapCores();
    void fade();
    void dropLeaving();
    void checkOverlap();
    void sendVolume(MpvCore &core, double part); // part は音の大きさの割合（0〜1）
    void refreshEqualizer();
    void rebuilt();
    void leaveEnd();
    void updateTimes();
    void updateEnded();
    QByteArray remoteOptions(const QString &path) const;
    void applyAhead();
    bool lostLink();
    void relink();
    void findSubtitles();
    void updateVideoSize();
    void applyFlip();
    void sendShaders();
    void readTracks(const mpv_node *tracks);
    void readSections(const mpv_node *chapters);
    void applySections();
    void edited(QList<Section> sections);
    void updateSection();
    void setLoop(double start, double end, bool section);
    void onProperty(const mpv_event_property &property);

    template<typename T>
    void update(T &member, const T &value, void (MpvPlayer::*changed)())
    {
        if (member == value)
            return;
        member = value;
        emit (this->*changed)();
    }

    std::shared_ptr<MpvCore> m_core;
    // 曲を重ねる時だけ 2 つ使う。前の曲は m_other で小さくなっていき、終わると次の出番を待つ
    std::shared_ptr<MpvCore> m_other;
    bool m_leaving = false; // m_other で前の曲が鳴っている
    double m_overlap = 0;
    bool m_overlapNext = false;
    bool m_overlapAsked = false;
    double m_fadeLength = 0;
    QElapsedTimer m_fadeClock; // 次の曲が開けてから数える
    QTimer m_fading;
    bool m_exclusive = false;
    bool m_holds = true;
    QByteArray m_audioDevice = "auto";
    QStringList m_upscaler; // 今かけているシェーダー
    QTimer m_watching;
    bool m_holding = false; // 読み込み待ちなので、一覧の絵を休ませている
    uint64_t m_openRound = 0; // 開くたびに増える。前のものへ聞いた返事を見分ける
    bool m_hasSound = false;
    double m_rate = 0; // 1 秒のコマ数
    qint64 m_dropped = -1;  // 前に見た時の、落ちたコマの数。-1 なら、次に見た時から数え始める
    int m_slowTimes = 0;
    bool m_rendererReady = false;
    bool m_light = false;   // GPU が無く、CPU で描いている。重い描き方をやめる
    bool m_enhance = false; // 輪郭を強める
    // 描く準備ができる前に頼まれたもの
    QString m_pending;
    bool m_pendingPaused = false;
    double m_pendingGain = 0;
    double m_pendingStart = 0;
    struct Part {
        double start = 0;
        double end = 0;
        bool operator==(const Part &) const = default;
    };
    Part m_part;     // 今の曲の範囲
    Part m_wanted;   // openPart から load へ渡す分
    Part m_nextPart; // 先に渡した曲の範囲
    double m_filePosition = 0; // ファイルの頭から数えた値
    double m_fileDuration = 0;
    bool m_queued = false;    // 次のものを渡してある
    bool m_advancing = false; // 次のものへ進んでいる途中
    QString m_advancedTo;     // 進んだ先。openPath で同じものを頼まれたら、読み直さない
    // MIDI は音にし終わってから開く。その間、頼まれたことを覚えておく
    struct MidiWait {
        QString path;
        bool paused = false;
        double gain = 0, start = 0, end = 0;
    };
    MidiWait m_midiOpen, m_midiQueue;
    void midiReady(const QString &path, const QString &reason);
    enum class Rest { No, Resting, Waking };
    Rest m_rest = Rest::No; // No でない間は、再生の部品から来る値（空や途中の値）を使わない
    QString m_file;         // 読んであるもの
    bool m_away = false;    // ネットワーク上のものを再生している
    double m_gain = 0;
    double m_nextGain = 0;
    double m_wantedGain = 0; // m_gain を近づけていく先
    QTimer m_gliding;
    bool m_opening = false; // 頼んだものが、まだ開いていない。今動かすと、前のものにかかる
    bool m_leveling = false;
    double m_sentLimit = 1;
    void glide();
    void sendLimit(double gain);
    QByteArray soundChain(const QList<double> &gains, double headroom) const; // 挟むもの全部
    Landing m_landing = Landing::Trusted;
    double m_aim = -1; // 飛び先（ファイルの中の秒）。無ければ -1
    int m_seeks = 0;   // 頼んで、まだ受け取られていないもの
    int m_aheadPercent = 10;
    int m_aheadMemory = 0;
    double m_ahead = 0;
    bool m_waiting = false;
    int m_waitingPercent = 0;
    int m_lostTries = 0;    // 切れてから、つなぎ直した回数
    bool m_relinkPlays = false;
    QTimer m_relinking;
    double m_restedAt = 0;
    bool m_moving = false;      // よその窓へ移る途中。描く準備ができるまで起こさない
    bool m_movingPlays = false; // 移った後に、続きを再生する
    double m_wakeTo = -1;     // 起きるのを待っている間に頼まれた行き先
    bool m_endKept = false;   // 終わった印を残してある。部品の側は、もう終わりにいない
    int m_tracksDue = 0;      // 足し直した字幕がこの数そろったら、選び直す
    QList<int> m_tracksWanted; // 音声・字幕・2 つ目の字幕
    QStringList m_addedSubtitles;
    bool m_loaded = false;
    bool m_paused = false;
    bool m_ended = false;
    bool m_eof = false;
    double m_position = 0;
    double m_duration = 0;
    double m_volume = 100;
    double m_wantedVolume = 100;
    bool m_disc = false;
    bool m_discMenu = false;
    QSizeF m_videoSize;
    QSize m_rawSize;       // 回す前
    int m_fileRotation = 0; // 動画に書いてある向き（スマホの縦の動画など）
    bool m_flipH = false;
    bool m_flipV = false;
    QHash<QByteArray, QByteArray> m_look; // 送ってある拡大と位置
    QStringList m_flips; // 反転のシェーダー
    double m_speed = 1;
    QList<double> m_gains;   // イコライザー。空なら切
    double m_headroom = 0;
    QList<double> m_sentGains; // 部品へ送ってある値
    double m_sentHeadroom = 0;
    QTimer m_shaping;
    bool m_chained = false;  // イコライザーの部品を挟んである
    bool m_chainOld = false; // 部品の最初の値が、今の値と違う
    QVariantList m_audioTracks;
    QVariantList m_subtitles;
    int m_audioTrack = 0;
    int m_subtitle = 0;
    int m_secondSubtitle = 0;
    QList<Section> m_sections;     // 今使っているもの
    QList<Section> m_fileSections; // 動画の中のもの
    QList<Section> m_givenSections;
    QString m_givenOrigin;
    QString m_sectionOrigin;
    QVariantList m_sectionRows;
    int m_section = -1;
    double m_sectionTarget = -1; // 区切りへ飛んでいる途中の行き先。続けて押した時は、ここから数える
    double m_loopStart = -1;
    double m_loopEnd = -1;
    bool m_loopingSection = false;
    double m_audioDelay = 0;
    double m_subtitleDelay = 0;
    QStringList m_shots;   // 保存を頼んだ順
    QString m_name;
    QString m_decoder;
    QString m_error;
};

// 音楽。アプリ全体で 1 つだけ使う
class MusicPlayer : public MpvPlayer
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit MusicPlayer(QObject *parent = nullptr)
        : MpvPlayer(parent, true)
    {
    }
};
