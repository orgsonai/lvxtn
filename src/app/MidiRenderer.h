#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

class QProcess;
class QTimer;

// MIDI を音（FLAC）にして、一時置き場に残す。アプリの中で 1 つ。
// 同じファイル・同じ音色なら作り直さない。作る数は 2 つまでで、優先度を下げる
class MidiRenderer : public QObject
{
    Q_OBJECT

public:
    static MidiRenderer &instance();

    // 音にする。もうあれば、次の回に finished が来る
    void want(const QString &path);
    // 作っている途中なら 0〜99。作っていなければ -1
    int percent(const QString &path) const;

    static constexpr qint64 kLimit = qint64(1) << 30; // 一時置き場の上限（1 GB）

signals:
    // reason が空なら、できた（Midi::source で使える）
    void finished(const QString &path, const QString &reason);
    void progressed(const QString &path, int percent);

private:
    explicit MidiRenderer(QObject *parent = nullptr);
    struct Job {
        QString path;
        QString font;
        QString out;
        double seconds = 0;
        int percent = 0;
        QProcess *process = nullptr;
    };
    void startNext();
    void finish(const QString &path, const QString &reason);
    void encode(Job &job);
    void prune(const QString &keep);
    static QProcess *spawn(QObject *parent);

    QHash<QString, Job> m_jobs; // 元の MIDI → 作っているもの
    QStringList m_queue;
    QTimer *m_meter;
};
