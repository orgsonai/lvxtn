#pragma once

#include "Lyrics.h"

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

// 曲を流しながら、歌詞に時刻を付ける。まず行の頭、次に文字ごと。
// 途中のものは lyrics.json に覚えておき、曲と同じ名前の .lrc へ保存する
class LyricMaker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY opened) // 作っている曲。していなければ空
    Q_PROPERTY(int stage READ stage WRITE setStage NOTIFY changed) // 0 歌詞を書く、1 行の頭、2 文字ごと、3 なぞる
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int row READ row NOTIFY changed)  // 次に時刻を付ける行
    Q_PROPERTY(int unit READ unit NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(int left READ left NOTIFY changed) // まだ時刻の無い行（文字ごとの時は、付け終わっていない行）
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit LyricMaker(const QString &file, QObject *parent = nullptr);
    ~LyricMaker() override;

    void open(const QString &path, const Lyrics &lyrics);
    Q_INVOKABLE void close();

    Q_INVOKABLE QString text() const;
    Q_INVOKABLE void setText(const QString &text); // 変わっていない行の時刻は残す

    Q_INVOKABLE void mark(double seconds);   // 今の行か文字に時刻を付けて、次へ
    Q_INVOKABLE void finish(double seconds); // 歌い終わり。次の行まで間がある時に使う
    Q_INVOKABLE void nudge(double seconds);  // 直前に付けた所か、選んだ所をずらす
    Q_INVOKABLE void clearHere();            // 今の行の時刻を消す
    Q_INVOKABLE void go(int row, int unit = 0);
    Q_INVOKABLE void step(int rows);
    Q_INVOKABLE void undo();

    // なぞる: 今の行の from〜to のまとまりを、seconds 秒かけて歌う。始まりは、前になぞった所の終わり
    Q_INVOKABLE bool trace(int from, int to, double seconds);
    // なぞった所を、実際に決められる範囲に直す: {from, to, start, length}。まだ長さが無ければ length は負
    Q_INVOKABLE QVariantMap reach(int from, int to) const;
    Q_INVOKABLE double startOf(int row) const; // 歌い出し。まだなら前の行の終わり。それも無ければ負
    Q_INVOKABLE void setStart(double seconds); // 今の行の歌い出し。もう付いた所は、一緒にずれる
    // 今の行のまとまり: [{text, traced}]
    Q_INVOKABLE QVariantList units() const;
    Q_INVOKABLE double sung(int row, double seconds) const; // その時に歌い終えている、まとまりの数（端数は途中）
    Q_INVOKABLE double resumeAt() const; // 聴き直す位置。今の所の少し前

    Q_INVOKABLE QString timeOf(int row) const;
    Q_INVOKABLE int rowAt(double seconds) const; // その時刻に歌っている行。-1 なら無い
    // 時刻を付けた文字を done、まだの文字を rest、次の文字に下線
    Q_INVOKABLE QString shown(int row, const QColor &done, const QColor &rest) const;

    // karaoke を切ると、行の時刻だけを書く。失敗したら理由を返す
    Q_INVOKABLE QString save(bool karaoke);
    Q_INVOKABLE QString target() const; // 保存する場所

    // 歌う時の 1 まとまりに分ける。日本語は 1 文字ずつ、英語は 1 語ずつ
    static QStringList split(const QString &text);

    QString path() const { return m_path; }
    int stage() const { return m_stage; }
    void setStage(int stage);
    int count() const { return int(m_now.lines.size()); }
    int row() const { return m_now.row; }
    int unit() const { return m_now.unit; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    int left() const;
    int revision() const { return m_revision; }
    Lyrics lyrics() const; // 今の形

signals:
    void opened();
    void changed();

private:
    struct Unit {
        QString text;
        qint64 start = -1;
        bool operator==(const Unit &) const = default;
    };
    struct Row {
        qint64 start = -1;
        qint64 end = -1;
        QList<Unit> units;
        QString text() const;
        bool blank() const { return units.isEmpty(); }
        bool complete() const;
        bool traced() const { return !units.isEmpty() && units.first().start >= 0 && end >= 0; }
        bool operator==(const Row &) const = default;
    };
    struct State {
        QList<Row> lines;
        int row = 0;
        int unit = 0;
    };
    static void shift(Row &row, qint64 by);
    bool finished(const Row &row) const; // 今の段で、する事が残っていない
    // まとまり i の始まり。i が数と同じなら、行の終わり。分からなければ -1
    static qint64 edge(const Row &row, int i);
    static Row makeRow(const QString &text);
    int next(int row, int step = 1) const; // 空の行を飛ばす。無ければ行の数か -1
    void remember();
    void touch();
    void write();
    bool valid() const { return m_now.row >= 0 && m_now.row < count(); }
    std::pair<int, int> lastMarked() const; // ずらす相手。無ければ -1

    QString m_file;
    QJsonObject m_drafts;
    QSet<QString> m_dirty; // まだ書いていない曲
    QTimer m_later;
    QString m_path;
    int m_stage = 0;
    int m_revision = 0;
    State m_now;
    QList<State> m_undo;
};
