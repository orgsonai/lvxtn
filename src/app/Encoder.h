#pragma once

#include "EncodePlan.h"

#include <QHash>
#include <QObject>
#include <QVariantMap>

class PlaylistModel;
class TaskPool;

// まとめて変換を進める。曲ごとの進み具合はプレイリストの行に書く。
// 書きかけは別の名前にし、終わってから正しい名前へ変える
class Encoder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int finished READ finished NOTIFY changed)
    Q_PROPERTY(int failed READ failed NOTIFY changed)
    Q_PROPERTY(int remaining READ remaining NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString message READ message NOTIFY changed)

public:
    Encoder(PlaylistModel *playlist, TaskPool *pool);

    bool running() const { return !m_tasks.isEmpty(); }
    int total() const { return int(m_jobs.size()); }
    int finished() const { return count(Done); }
    int failed() const { return count(Failed); }
    int remaining() const { return total() - finished(); }
    int waiting() const { return int(m_tasks.size()); } // まだ終わっていない曲。失敗した曲は数えない
    double progress() const;
    QString message() const { return m_message; }

    // 選べる形式: [{id, label, lossless, bitrates, defaultBitrate}]
    Q_INVOKABLE QVariantList formats() const;
    // 前に使った設定。初めてなら最初の値
    Q_INVOKABLE QVariantMap settings() const;
    // 名前を付けて残した設定。同じ名前なら上書きする
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    QStringList presets() const;
    Q_INVOKABLE QVariantMap preset(const QString &name) const;
    Q_INVOKABLE QString presetOf(const QVariantMap &settings) const; // 今の設定と同じもの。無ければ空
    Q_INVOKABLE void savePreset(const QString &name, const QVariantMap &settings);
    Q_INVOKABLE void removePreset(const QString &name);
    // 始める前の見通し: {jobs, existing, skipped, lossyAgain, example}
    Q_INVOKABLE QVariantMap preview(const QVariantMap &settings) const;
    Q_INVOKABLE void start(const QVariantMap &settings);
    Q_INVOKABLE void stop();
    // 止めた曲と失敗した曲だけを、もう一度
    Q_INVOKABLE void resume();

signals:
    void changed();
    void progressChanged();
    void presetsChanged();

private:
    enum State { Waiting, Done, Failed, Stopped };
    struct Item {
        EncodePlan::Job job;
        int entry = 0; // プレイリストの曲の番号
        State state = Waiting;
        double progress = 0;
        QString title;
    };
    int count(State state) const;
    EncodePlan::Plan plan(const QVariantMap &settings, QList<int> *entries = nullptr) const;
    void launch(int index);
    void finish(int index, bool ok, const QString &note);
    void finishAll();

    PlaylistModel *m_playlist;
    TaskPool *m_pool;
    QList<Item> m_jobs;
    QHash<int, int> m_tasks; // 何番目の曲 → TaskPool の番号
    EncodePlan::Existing m_existing = EncodePlan::Existing::Rename;
    bool m_makePlaylist = true;
    QString m_directory;
    QString m_playlistFile; // この変換で作ったプレイリスト
    QString m_message;
};
