#pragma once

#include "Loudness.h"
#include "MediaInfo.h"
#include "SongCut.h"
#include "TaskPool.h"

#include <QJsonObject>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include <functional>
#include <memory>

// 曲の一部を消してつなぎ、フェードと音量を付けて、別名で書き出す。元のファイルには書かない。
// 途中のものは songcuts.json に覚えておく。時刻は、ことわりが無ければ元の曲の秒
class SongEditor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY opened) // 編集している曲。していなければ空
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(double length READ length NOTIFY changed)
    Q_PROPERTY(double resultLength READ resultLength NOTIFY changed)
    // 消す所: [{from, to, joined, shift, match, at}]。joined なら前後がつながる。at は出来上がりの秒
    Q_PROPERTY(QVariantList cuts READ cuts NOTIFY changed)
    Q_PROPERTY(QVariantMap options READ options NOTIFY changed) // align fadeIn fadeOut level levelAt levelBy
    Q_PROPERTY(bool touched READ touched NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString previewFile READ previewFile NOTIFY previewChanged) // 今の形で聴けるもの。無ければ空
    Q_PROPERTY(bool rendering READ rendering NOTIFY previewChanged)
    Q_PROPERTY(QVariant loudness READ loudness NOTIFY previewChanged) // 今の形の、音量を変える前の大きさ。まだなら空
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY savingChanged)

public:
    explicit SongEditor(const QString &file, QObject *parent = nullptr);
    ~SongEditor() override;

    void open(const QString &path);
    Q_INVOKABLE void close(); // 書き出している分は続ける

    Q_INVOKABLE void remove(double from, double to);
    // ここを残す。まだ何も消していなければ、ほかを全部消す。消した後は、消した所からここを戻す。
    // もう残っていて何も変わらなければ偽
    Q_INVOKABLE bool keep(double from, double to);
    Q_INVOKABLE void restore(int cut); // cuts の何番目かを、丸ごと戻す
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void reset();

    Q_INVOKABLE double toResult(double original) const { return SongCut::toResult(m_pieces, original); }
    Q_INVOKABLE double toOriginal(double result) const { return SongCut::toOriginal(m_pieces, result); }

    // 今の形で聴けるものを用意する。できたら prepared
    Q_INVOKABLE void prepare();

    // options: {format, bitrate}。format が空なら元と同じ（作れない形式なら FLAC）。
    // bitrate が 0 なら元と同じ。音質は元より良くならないので、元より大きくはしない
    Q_INVOKABLE QVariantList formats() const; // Encoder のものと同じ
    Q_INVOKABLE QString formatFor(const QVariantMap &options) const; // 実際に使う形式
    Q_INVOKABLE int bitrateFor(const QVariantMap &options) const;     // 実際の音質（kbps）。可逆の形式なら 0
    Q_INVOKABLE double originalSize() const; // 元のファイルの大きさ（バイト）
    Q_INVOKABLE QVariantMap saveOptions() const;
    Q_INVOKABLE QUrl suggested(const QVariantMap &options) const;
    Q_INVOKABLE void save(const QVariantMap &options, const QUrl &place = {});
    Q_INVOKABLE void stopSaving();

    // 波形を描くため: from から to までの、一番低い所と高い所（-1〜1）
    std::pair<float, float> span(double from, double to) const;

    QString path() const { return m_path; }
    bool ready() const { return m_ready; }
    double length() const { return m_length; }
    double resultLength() const { return SongCut::lengthOf(m_pieces); }
    QVariantList cuts() const;
    QVariantMap options() const;
    bool touched() const { return !(m_now == State()); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString previewFile() const;
    bool rendering() const { return m_renderTask != 0; }
    QVariant loudness() const;
    bool saving() const { return m_saveTask != 0; }
    double progress() const { return m_progress; }

signals:
    void opened();
    void changed();
    void previewChanged();
    void prepared();
    void savingChanged();
    void saved(const QString &path);
    void failed(const QString &reason);

private:
    struct State {
        QList<SongCut::Range> cuts;
        bool align = true;
        double fadeIn = 0;
        double fadeOut = 0;
        QString level = QStringLiteral("keep"); // keep / target / shift
        double levelAt = -16;
        double levelBy = 0;
        bool operator==(const State &) const = default;
    };
    static QJsonObject toJson(const State &state);
    static State fromJson(const QJsonObject &json, double length);
    void change(const State &next, const QString &what = {});
    void update(); // つなぎ目を求め直す
    void loaded();
    void giveUp(const QString &reason);
    void write();
    QString graph(const QString &tail = {}) const;
    // 今の形の音量の部品を渡す。測る必要があれば、先に測る。task は、測っている仕事の番号の置き場
    void withLevel(int *task, std::function<void(const QString &)> then);
    QString key() const;
    QString measureKey() const { return m_path + QLatin1Char('|') + graph(); }
    void startSaving(const QString &format, int bitrate, const QString &target, const QString &level);

    QString m_file;
    QJsonObject m_drafts;
    bool m_dirty = false;
    QTimer m_later;
    TaskPool m_pool;
    QString m_path;
    int m_probeTask = 0;
    int m_readTask = 0;
    bool m_probed = false;
    bool m_ready = false;
    MediaInfo m_info;
    bool m_timedLyrics = false;
    QByteArray m_sound; // 16 bit、1 本にまとめたもの
    QList<std::pair<qint16, qint16>> m_blocks; // まとまりごとの、一番低い所と高い所
    double m_length = 0;
    State m_now;
    QList<State> m_undo;
    QList<State> m_redo;
    QString m_lastWhat; // 続けて動かした同じつまみは、1 回の変更にする
    QList<SongCut::Seam> m_seams;
    QList<SongCut::Piece> m_pieces;

    std::unique_ptr<QTemporaryDir> m_place;
    int m_renderTask = 0;
    int m_renders = 0;
    QString m_rendered;
    QString m_renderedKey;
    QString m_measuredKey;
    Loudness::Track m_measured;

    int m_saveTask = 0;
    double m_progress = 0;
    QString m_partial;
};
