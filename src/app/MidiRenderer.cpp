#include "MidiRenderer.h"

#include "Midi.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>

#include <algorithm>
#include <unistd.h>

namespace {
constexpr int kAtOnce = 2;
} // namespace

MidiRenderer &MidiRenderer::instance()
{
    static MidiRenderer *one = new MidiRenderer;
    return *one;
}

MidiRenderer::MidiRenderer(QObject *parent)
    : QObject(parent)
    , m_meter(new QTimer(this))
{
    // 閉じる時に、作りかけを残さない
    if (QCoreApplication *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, [this] {
            for (Job &job : m_jobs) {
                if (job.process) {
                    job.process->disconnect(this);
                    job.process->kill();
                    job.process->waitForFinished(1000);
                }
                QFile::remove(job.out + QStringLiteral(".part.wav"));
                QFile::remove(job.out + QStringLiteral(".part.flac"));
            }
        });
    }
    // 書きかけの WAV の大きさから、どこまでできたかを見る
    m_meter->setInterval(250);
    connect(m_meter, &QTimer::timeout, this, [this] {
        for (Job &job : m_jobs) {
            if (!job.process || job.seconds <= 0)
                continue;
            const double done = double(QFileInfo(job.out + QStringLiteral(".part.wav")).size()) / (44100.0 * 2 * 4);
            const int percent = std::clamp(int(done / job.seconds * 90), 0, 95);
            if (percent != job.percent) {
                job.percent = percent;
                emit progressed(job.path, percent);
            }
        }
    });
}

QProcess *MidiRenderer::spawn(QObject *parent)
{
    auto *process = new QProcess(parent);
    process->setChildProcessModifier([] { [[maybe_unused]] const int result = ::nice(10); });
    process->setStandardInputFile(QProcess::nullDevice());
    process->setStandardOutputFile(QProcess::nullDevice());
    process->setProcessChannelMode(QProcess::SeparateChannels);
    return process;
}

void MidiRenderer::want(const QString &wanted)
{
    const QString path = QFileInfo(wanted).absoluteFilePath();
    if (m_jobs.contains(path))
        return;
    const QString font = Midi::font();
    if (font.isEmpty()) {
        QMetaObject::invokeMethod(this, [this, path] {
            emit finished(path, tr("MIDI を鳴らす音色（SoundFont）が見つかりません。soundfont-fluid などを入れてください。"));
        }, Qt::QueuedConnection);
        return;
    }
    const QString out = Midi::renderedFor(path, font);
    if (QFileInfo::exists(out)) {
        QFile(out).setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime); // 使った順に残す
        QMetaObject::invokeMethod(this, [this, path] { emit finished(path, {}); }, Qt::QueuedConnection);
        return;
    }
    Job job{path, font, out};
    QFile file(path);
    if (file.open(QIODevice::ReadOnly) && file.size() < 32 * 1024 * 1024) {
        if (const auto song = Midi::read(file.readAll()))
            job.seconds = song->seconds;
    }
    m_jobs.insert(path, job);
    m_queue << path;
    startNext();
}

int MidiRenderer::percent(const QString &path) const
{
    const auto it = m_jobs.constFind(QFileInfo(path).absoluteFilePath());
    return it == m_jobs.cend() ? -1 : it->percent;
}

void MidiRenderer::startNext()
{
    const auto running = std::count_if(m_jobs.cbegin(), m_jobs.cend(), [](const Job &job) { return job.process; });
    if (running >= kAtOnce || m_queue.isEmpty())
        return;
    Job &job = m_jobs[m_queue.takeFirst()];
    QDir().mkpath(QFileInfo(job.out).absolutePath());
    const QString wav = job.out + QStringLiteral(".part.wav");
    QFile::remove(wav);
    job.process = spawn(this);
    const QString path = job.path;
    connect(job.process, &QProcess::errorOccurred, this, [this, path](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(path, tr("MIDI を鳴らすには FluidSynth が要ります。fluidsynth を入れてください。"));
    });
    connect(job.process, &QProcess::finished, this, [this, path, wav](int code, QProcess::ExitStatus status) {
        auto it = m_jobs.find(path);
        if (it == m_jobs.end())
            return;
        it->process->deleteLater();
        it->process = nullptr;
        if (status != QProcess::NormalExit || code != 0 || QFileInfo(wav).size() <= 44) {
            QFile::remove(wav);
            finish(path, tr("この MIDI を音にできませんでした。"));
            return;
        }
        encode(*it);
    });
    job.process->start(QStringLiteral("fluidsynth"), Midi::renderArguments(job.font, job.path, wav));
    m_meter->start();
}

// 音割れしないように抑えてから、FLAC にする
void MidiRenderer::encode(Job &job)
{
    const QString wav = job.out + QStringLiteral(".part.wav"), part = job.out + QStringLiteral(".part.flac");
    job.process = spawn(this);
    const QString path = job.path, out = job.out;
    connect(job.process, &QProcess::finished, this, [this, path, wav, part, out](int code, QProcess::ExitStatus status) {
        auto it = m_jobs.find(path);
        if (it == m_jobs.end())
            return;
        it->process->deleteLater();
        it->process = nullptr;
        QFile::remove(wav);
        if (status != QProcess::NormalExit || code != 0 || !QFile::rename(part, out)) {
            QFile::remove(part);
            finish(path, tr("この MIDI を音にできませんでした。"));
            return;
        }
        prune(out);
        finish(path, {});
    });
    connect(job.process, &QProcess::errorOccurred, this, [this, path, wav](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            QFile::remove(wav);
            finish(path, tr("ffmpeg が見つかりません。FFmpeg を入れてください。"));
        }
    });
    job.process->start(QStringLiteral("ffmpeg"),
                       {QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
                        QStringLiteral("-i"), QStringLiteral("file:") + wav, QStringLiteral("-af"),
                        QStringLiteral("alimiter=limit=0.95:level=0"), QStringLiteral("-c:a"), QStringLiteral("flac"),
                        QStringLiteral("-sample_fmt"), QStringLiteral("s16"), QStringLiteral("-f"), QStringLiteral("flac"),
                        QStringLiteral("file:") + part});
}

void MidiRenderer::finish(const QString &path, const QString &reason)
{
    auto it = m_jobs.find(path);
    if (it == m_jobs.end())
        return;
    if (it->process) {
        it->process->disconnect(this);
        it->process->kill();
        it->process->deleteLater();
    }
    m_jobs.erase(it);
    m_queue.removeAll(path);
    if (std::none_of(m_jobs.cbegin(), m_jobs.cend(), [](const Job &job) { return job.process; }) && m_queue.isEmpty())
        m_meter->stop();
    emit finished(path, reason);
    startNext();
}

void MidiRenderer::prune(const QString &keep)
{
    QFileInfoList files = QDir(Midi::cacheDir()).entryInfoList({QStringLiteral("*.flac")}, QDir::Files, QDir::Time); // 新しい順
    qint64 total = 0;
    for (const QFileInfo &file : std::as_const(files)) {
        total += file.size();
        if (total > kLimit && file.absoluteFilePath() != keep)
            QFile::remove(file.absoluteFilePath());
    }
}
