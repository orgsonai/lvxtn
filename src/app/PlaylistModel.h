#pragma once

#include "M3u.h"
#include "MediaInfo.h"

#include <QAbstractListModel>
#include <QTimer>
#include <QUrl>

#include <optional>

class Encoder;
class QThread;
class TaskPool;
class TrackCache;

// プレイリスト 1 本。曲の並び、選んだ曲、音量揃え、変換の進み具合を持つ。
// アプリのプレイリスト置き場にあるものは、変えるたびに自動で保存する。
// ほかの場所のファイルは書き換えず、最初に変えた時に置き場へ写しを作る
class PlaylistModel : public QAbstractListModel
{
    Q_OBJECT
    Q_MOC_INCLUDE("Encoder.h")
    Q_PROPERTY(QString name READ name NOTIFY fileChanged)
    Q_PROPERTY(QString file READ file NOTIFY fileChanged)
    Q_PROPERTY(int count READ count NOTIFY contentChanged)
    Q_PROPERTY(double duration READ duration NOTIFY contentChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY contentChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(int current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool align READ align WRITE setAlign NOTIFY alignChanged)
    Q_PROPERTY(QString alignTo READ alignTo WRITE setAlignTo NOTIFY alignChanged)
    Q_PROPERTY(double alignValue READ alignValue WRITE setAlignValue NOTIFY alignChanged)
    Q_PROPERTY(bool keepAlbums READ keepAlbums WRITE setKeepAlbums NOTIFY alignChanged)
    Q_PROPERTY(double target READ target NOTIFY gainsChanged)
    Q_PROPERTY(double lowered READ lowered NOTIFY gainsChanged)
    Q_PROPERTY(int unmeasured READ unmeasured NOTIFY gainsChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(Encoder *encoder READ encoder CONSTANT)

public:
    enum Role {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        PathRole,
        DurationRole,
        MissingRole,
        SelectedRole,
        PlayingRole,
        LufsRole,
        GainRole,
        JobRole,
        ProgressRole,
        NoteRole,
    };
    enum Job { NoJob, Waiting, Running, Done, Failed, Stopped };
    Q_ENUM(Job)

    struct Entry {
        int id = 0; // 並べ替えても変わらない番号
        QString path;
        QString title; // ファイルの情報がまだ無い時に使う
        double duration = 0;
        // ファイルの一部だけを 1 曲にする時（CUE シート）。M3u::Entry と同じ
        double start = 0;
        double end = 0;
        QString artist;
        QString album;
        int track = 0;
        bool part() const { return start > 0 || end > 0; }
        QString range() const; // 同じファイルの中の曲を見分ける名前。全体なら空
        bool missing = false;
        bool selected = false;
        double expected = 0; // 探し直した曲の、前の長さ。違えば別の曲かもしれない
        std::optional<MediaInfo> info;
        std::optional<Loudness::Track> loudness;
        bool probing = false;
        bool measuring = false;
        bool measureFailed = false;
        double gain = 0;
        Job job = NoJob;
        double progress = 0;
        QString note;
    };

    // home はアプリのプレイリスト置き場
    PlaylistModel(const QString &home, TaskPool *pool, TrackCache *cache, QObject *parent = nullptr);
    ~PlaylistModel() override;

    bool load(const QString &file);

    QString name() const;
    QString file() const { return m_file; }
    int count() const { return int(m_entries.size()); }
    double duration() const;
    int selectedCount() const;
    int missingCount() const;
    bool searching() const { return m_search != nullptr; }
    int current() const;
    bool align() const { return m_align; }
    QString alignTo() const { return m_alignTo; }
    double alignValue() const { return m_alignValue; }
    bool keepAlbums() const { return m_keepAlbums; }
    double target() const { return m_target; }
    double lowered() const { return m_lowered; }
    int unmeasured() const;
    QString message() const { return m_message; }
    Encoder *encoder() const { return m_encoder; }

    void setAlign(bool on);
    void setAlignTo(const QString &mode); // average / value / track
    void setAlignValue(double lufs);
    void setKeepAlbums(bool keep);

    const QList<Entry> &entries() const { return m_entries; }
    bool analyzing() const; // 曲の情報をまだ調べている
    void setJob(int id, Job job, double progress = 0, const QString &note = {});

    // 鳴らす側（Session）が使う
    void setCurrent(int row);
    int playableFrom(int row, int step) const; // 見つからない曲を飛ばす。無ければ -1
    double playbackGain(int row) const;

    // 今のプレイリスト。ファイルを持たず、保存もしない。残す時だけ、名前を付けて置き場へ書く
    void setLoose() { m_loose = true; }
    void keepOnly(const M3u::Entry &entry); // これ 1 つだけにする。場所が空なら、空にする
    void forget() { m_save.stop(); } // ファイルを捨てた後に、書き戻さない
    Q_INVOKABLE bool keepAs(const QString &name);
    Q_INVOKABLE void removeAt(int row);
    // NAS につながった。同じ所のものを、つないだ先の場所に書き替える
    void settle(const QString &url, const QString &local);

    Q_INVOKABLE void add(const QList<QUrl> &urls);
    void addPaths(const QStringList &paths);
    void addEntries(const QList<M3u::Entry> &found);
    Q_INVOKABLE void select(int row, int modifiers = 0);
    Q_INVOKABLE void selectStep(int step);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE int selectDuplicates();
    // 見つからない曲を、このフォルダの奥まで探して差し替える。見つけた曲は選んだ状態にする
    Q_INVOKABLE void findMissing(const QUrl &folder);
    void recheck() { probe(); } // ファイルが今もあるかを見直す
    // 複数選んでいる時も 1 つだけ。最後に選んだ曲
    Q_INVOKABLE int focusRow() const;
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void moveSelected(int step);
    Q_INVOKABLE void moveTo(int row, int target);
    Q_INVOKABLE bool rename(const QString &name);
    Q_INVOKABLE bool exportTo(const QUrl &url);
    // 選んだ 1 曲の大きさに、ほかの曲を合わせる
    Q_INVOKABLE void alignToSelected();
    Q_INVOKABLE void measure();
    void saveNow();
    void flush(); // 待っている保存があれば、今書く

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void fileChanged();
    void contentChanged();
    void selectionChanged();
    void currentChanged();
    void alignChanged();
    void gainsChanged();
    void analyzed();
    void searchingChanged();
    void messageChanged();

private:
    int rowOf(int id) const;
    void touchRow(int row);
    void touchAll();
    void edited();
    void probe();
    static QList<M3u::Entry> read(const QString &file, bool *ok = nullptr, int *skipped = nullptr);
    Entry makeEntry(const M3u::Entry &row);
    QList<M3u::Entry> rows() const;
    static void setInfo(Entry &entry, const MediaInfo &info);
    void updateGains();
    void setMessage(const QString &message);
    void loadAlign();
    void saveAlign();
    static QString titleOf(const Entry &entry);

    QString m_home;
    TaskPool *m_pool;
    TrackCache *m_cache;
    Encoder *m_encoder;
    QThread *m_search = nullptr;
    QString m_file;
    bool m_loose = false;
    QList<Entry> m_entries;
    int m_nextId = 1;
    int m_currentId = 0;
    int m_anchorId = 0; // 最後に選んだ曲
    int m_trackId = 0;  // 「選んだ 1 曲」に合わせる時の曲
    bool m_align = false;
    QString m_alignTo = QStringLiteral("average");
    double m_alignValue = -16;
    bool m_keepAlbums = false;
    double m_target = 0;
    double m_lowered = 0;
    QString m_message;
    QTimer m_save;
};
