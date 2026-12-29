#pragma once

#include "Loudness.h"
#include "MediaInfo.h"
#include "SongJoin.h"
#include "TaskPool.h"

#include <QJsonObject>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include <functional>
#include <memory>
#include <optional>

// プレイリストの曲を並べて、1 つの曲にする。元のファイルには書かない。
// 途中のものは songjoin.json に、並びごとに覚えておく
class SongJoiner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY opened)
    Q_PROPERTY(QString name READ name NOTIFY opened)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(int left READ left NOTIFY loadingChanged)   // まだ読んでいる曲の数
    Q_PROPERTY(int total READ total NOTIFY loadingChanged)
    Q_PROPERTY(double length READ length NOTIFY changed)
    // [{id, title, lane, first, gap, at, end, from, to, length, gain, fadeIn, fadeOut}]。length は曲の元の長さ
    Q_PROPERTY(QVariantList clips READ clips NOTIFY changed)
    Q_PROPERTY(int lanes READ lanes NOTIFY changed) // 使っている段の数
    Q_PROPERTY(bool even READ even NOTIFY changed)  // 曲の音量を揃える
    Q_PROPERTY(double evenAt READ evenAt NOTIFY changed)
    Q_PROPERTY(bool touched READ touched NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY savingChanged)

public:
    struct Source {
        QString path;
        QString title;
        QString artist;
        QString album;
        double start = 0; // ファイルの一部だけの時。end が 0 なら最後まで
        double end = 0;
        std::optional<Loudness::Track> loudness; // 測ってあれば
    };
    static constexpr int kMost = 200;

    explicit SongJoiner(const QString &file, QObject *parent = nullptr);
    ~SongJoiner() override;

    // key は並びを見分ける名前。同じ曲の並びなら、前の続きから
    void open(const QString &key, const QString &name, const QList<Source> &songs);
    Q_INVOKABLE void close(); // 書き出している分は続ける

    Q_INVOKABLE void add(const QList<QUrl> &files); // 段 1 の後ろへ
    Q_INVOKABLE void remove(int id);
    Q_INVOKABLE void set(int id, const QString &key, double value); // gap from to gain fadeIn fadeOut
    Q_INVOKABLE void setGaps(double seconds); // 段 1 の全部の間
    Q_INVOKABLE void setEven(bool on, double at);
    Q_INVOKABLE void swap(int id, int by);
    Q_INVOKABLE void move(int id, int lane, double at, double snap = 0);
    Q_INVOKABLE QVariantMap moving(int id, int lane, double at, double snap = 0) const; // 動かすとどうなるか {what, gap}
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void reset();

    // at からの、聴けるものを用意する。できたら prepared。next なら、鳴らしているものの続き
    Q_INVOKABLE void prepare(double at, bool next = false);
    Q_INVOKABLE void stopPreparing();

    Q_INVOKABLE QString formatFor(const QVariantMap &options) const; // options は SongEditor と同じ
    Q_INVOKABLE int bitrateFor(const QVariantMap &options) const;
    Q_INVOKABLE double originalSize() const;
    Q_INVOKABLE QVariantList formats() const;
    Q_INVOKABLE QUrl suggested(const QVariantMap &options) const;
    Q_INVOKABLE void save(const QVariantMap &options, const QUrl &place = {});
    Q_INVOKABLE void stopSaving();

    // 波形を描くため: clips の何番目かの曲の、from から to まで（曲の中の秒）
    std::pair<float, float> span(int row, double from, double to) const;
    const QList<SongJoin::Clip> &shape() const { return m_now.clips; }

    bool active() const { return !m_key.isEmpty(); }
    QString name() const { return m_name; }
    bool ready() const { return m_ready; }
    int left() const { return int(m_loading.size()); }
    int total() const { return int(m_songs.size()); }
    double length() const { return SongJoin::lengthOf(m_now.clips); }
    QVariantList clips() const;
    int lanes() const;
    bool even() const { return m_now.even; }
    double evenAt() const { return m_now.evenAt; }
    bool touched() const { return m_ready && !(m_now == m_first); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool saving() const { return m_saveTask != 0; }
    double progress() const { return m_progress; }

signals:
    void opened();
    void changed();
    void loadingChanged();
    void prepared(const QString &file, double at, double end, bool next);
    void savingChanged();
    void saved(const QString &path);
    void failed(const QString &reason);

private:
    struct Song {
        Source source;
        MediaInfo info;
        double length = 0;
        QList<std::pair<qint8, qint8>> blocks; // 0.01 秒ごとの、一番低い所と高い所
        bool bad = false;
        std::optional<Loudness::Track> loudness;
    };
    struct State {
        QList<SongJoin::Clip> clips;
        bool even = false;
        double evenAt = -16;
        bool operator==(const State &) const = default;
    };
    static QString songKey(const Source &source);
    int songFor(const Source &source); // 無ければ足して、読み始める
    void load(int song);
    void loadedOne(int song);
    void loadedAll();
    QJsonObject toJson() const;
    std::optional<State> fromJson(const QJsonObject &json) const;
    void change(State next, const QString &what = {});
    void update();
    void write();
    int rowOf(int id) const;
    // 曲の大きさを揃える分も入れた並びを渡す。測る必要があれば、先に測る
    void withGains(int *task, const State &state, std::function<void(const QList<SongJoin::Clip> &)> then);
    SongJoin::Render render(const QList<SongJoin::Clip> &clips, double from = 0, double to = 0) const;
    MediaInfo mixed(const QString &format) const; // 書き出す音の、もとになる細かさなど

    QString m_file;
    QJsonObject m_drafts;
    bool m_dirty = false;
    QTimer m_later;
    TaskPool m_pool;
    QString m_key;
    QString m_name;
    QList<Source> m_listed; // 開いた時の並び
    QList<Song> m_songs;
    QHash<int, int> m_loading; // 曲 → 残りの仕事
    QList<int> m_loadTasks;
    QList<int> m_adding; // 読み終わったら、後ろへ足す曲
    bool m_ready = false;
    int m_nextId = 1;
    State m_first;
    State m_now;
    QList<State> m_undo;
    QList<State> m_redo;
    QString m_lastWhat;

    std::unique_ptr<QTemporaryDir> m_place;
    int m_renderTask = 0;
    int m_renders = 0;
    QStringList m_rendered; // 新しいものほど後ろ

    int m_saveTask = 0;
    double m_progress = 0;
    QString m_partial;
};
