#include "TaskPool.h"

#include "MidiRenderer.h"
#include "Midi.h"

#include <QFileInfo>
#include <QProcess>
#include <QThread>

#include <algorithm>
#include <memory>
#include <unistd.h>

TaskPool::TaskPool(QObject *parent)
    : QObject(parent)
    , m_limit(std::max(1, QThread::idealThreadCount()))
{
    connect(&MidiRenderer::instance(), &MidiRenderer::finished, this, &TaskPool::midiReady);
}

TaskPool::~TaskPool()
{
    m_waiting.clear();
    const QList<int> ids = m_running.keys();
    for (int id : ids)
        cancel(id);
}

void TaskPool::setLimit(int limit)
{
    m_limit = limit > 0 ? limit : std::max(1, QThread::idealThreadCount());
    startNext();
}

int TaskPool::add(QObject *owner, const QString &program, const QStringList &arguments, Done done,
                  Progress progress)
{
    const int id = m_nextId++;
    m_waiting.append({id, program, arguments, std::move(done), std::move(progress)});
    connect(owner, &QObject::destroyed, this, [this, id] { cancel(id); });
    // 呼んだ側が番号を覚えてから始める
    QMetaObject::invokeMethod(this, &TaskPool::startNext, Qt::QueuedConnection);
    return id;
}

void TaskPool::cancel(int id)
{
    m_waiting.removeIf([id](const Task &task) { return task.id == id; });
    m_parked.removeIf([id](const Task &task) { return task.id == id; });
    m_answering.remove(id);
    QProcess *process = m_running.take(id);
    if (!process)
        return;
    process->disconnect(this);
    process->kill();
    process->waitForFinished(1000); // 書きかけのファイルを消せるように、終わるのを待つ
    process->deleteLater();
    QMetaObject::invokeMethod(this, &TaskPool::startNext, Qt::QueuedConnection);
}

void TaskPool::startNext()
{
    while (m_running.size() < m_limit && !m_waiting.isEmpty()) {
        Task task = m_waiting.takeFirst();
        if (prepare(task))
            start(task);
    }
}

namespace {
QString midiPath(const QStringList &arguments, int index)
{
    QString path = arguments[index];
    if (path.startsWith(QLatin1String("file:")))
        path.remove(0, 5);
    return QFileInfo(path).absoluteFilePath();
}
} // namespace

// MIDI は FFmpeg が読めない。ffprobe の代わりに中身を読んで答え、ほかの道具には音にしたものを渡す。
// まだ無ければ、できるまで待たせる
bool TaskPool::prepare(Task &task)
{
    const int index = Midi::argument(task.arguments);
    if (index < 0)
        return true;
    const QString path = midiPath(task.arguments, index);
    if (task.program == QLatin1String("ffprobe")) {
        const QByteArray json = Midi::probe(path);
        m_answering.insert(task.id);
        QMetaObject::invokeMethod(this, [this, id = task.id, done = task.done, json] {
            if (m_answering.remove(id)) // 待つ間に止められていない
                done(Result{!json.isEmpty(), false, json, {}});
        }, Qt::QueuedConnection);
        return false;
    }
    const QString sound = Midi::source(path);
    if (sound != path) {
        task.arguments = Midi::swap(task.arguments, index, sound);
        return true;
    }
    m_parked.append(task);
    MidiRenderer::instance().want(path);
    return false;
}

void TaskPool::midiReady(const QString &path, const QString &reason)
{
    QList<Task> ready;
    for (qsizetype i = m_parked.size() - 1; i >= 0; --i) {
        const int index = Midi::argument(m_parked[i].arguments);
        if (index >= 0 && midiPath(m_parked[i].arguments, index) == path)
            ready.prepend(m_parked.takeAt(i));
    }
    for (Task &task : ready) {
        if (reason.isEmpty())
            m_waiting.prepend(task); // 先に頼まれていたので、前へ
        else
            task.done(Result{false, false, {}, reason.toUtf8()});
    }
    startNext();
}

void TaskPool::start(const Task &task)
{
    auto *process = new QProcess(this);
    m_running.insert(task.id, process);
    process->setChildProcessModifier([] { [[maybe_unused]] const int result = ::nice(10); });
    process->setStandardInputFile(QProcess::nullDevice());

    const auto output = std::make_shared<QByteArray>();
    connect(process, &QProcess::readyReadStandardOutput, this, [process, output, progress = task.progress] {
        *output += process->readAllStandardOutput();
        if (progress) {
            progress(*output);
            *output = output->right(4096); // 進み具合は最後の所だけあればよい
        }
    });

    const auto finish = [this, id = task.id, process, output, done = task.done](bool ok, bool missing) {
        if (m_running.take(id) != process)
            return;
        Result result{ok, missing, *output + process->readAllStandardOutput(), process->readAllStandardError()};
        process->deleteLater();
        startNext();
        done(result);
    };
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0, false);
    });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false, true);
    });
    process->start(task.program, task.arguments);
}
