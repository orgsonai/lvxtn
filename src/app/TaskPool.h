#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

class QProcess;

// ffmpeg などを別のプロセスで動かす。同時に動かす数を抑え、優先度を下げるので、
// 変換している間も普通に聴ける
class TaskPool : public QObject
{
    Q_OBJECT

public:
    struct Result {
        bool ok = false;
        bool missing = false; // 道具そのものが見つからない
        QByteArray output;
        QByteArray log;
    };
    using Done = std::function<void(const Result &)>;
    using Progress = std::function<void(const QByteArray &)>;

    explicit TaskPool(QObject *parent = nullptr);
    ~TaskPool() override;

    // 0 なら CPU の数に合わせる。動いている仕事は止めない
    void setLimit(int limit);

    // owner が消えたら、その仕事も止める。止めた仕事の done は呼ばれない
    int add(QObject *owner, const QString &program, const QStringList &arguments, Done done,
            Progress progress = {});
    void cancel(int id);

private:
    struct Task {
        int id;
        QString program;
        QStringList arguments;
        Done done;
        Progress progress;
    };
    void startNext();
    void start(const Task &task);
    bool prepare(Task &task);
    void midiReady(const QString &path, const QString &reason);

    int m_limit;
    int m_nextId = 1;
    QList<Task> m_waiting;
    QHash<int, QProcess *> m_running;
    QList<Task> m_parked;  // MIDI を音にし終わるのを待っている
    QSet<int> m_answering; // 道具を動かさずに答える途中
};
