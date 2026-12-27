#include "Rhythm.h"

#include "Remote.h"

#include <QProcess>

#include <algorithm>
#include <cmath>
#include <unistd.h>
#include <utility>

namespace {
constexpr qint64 kPiece = 1 << 16; // 1 度に調べる量。画面が引っかからないように小さくする

// 時間 half で半分まで近づく割合。描く回数が変わっても、同じ速さで動く
float toward(double seconds, double half)
{
    return float(1 - std::exp2(-seconds / half));
}
} // namespace

Rhythm::Rhythm(QObject *parent)
    : QObject(parent)
{
}

Rhythm::~Rhythm()
{
    stop();
}

void Rhythm::stop()
{
    if (QProcess *process = std::exchange(m_process, nullptr)) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(1000);
        delete process;
    }
}

void Rhythm::open(const QString &path, double start, double end)
{
    const QString song = path.isEmpty() ? QString() : QStringLiteral("%1\n%2\n%3").arg(path).arg(start).arg(end);
    if (std::exchange(m_song, song) == song)
        return;
    stop();
    m_spectrum.clear();
    m_told = -1;
    // http の曲は、同じものを 2 度受け取ることになるので読まない
    if (path.isEmpty() || Remote::isAddress(path))
        return;
    QStringList arguments{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin")};
    if (start > 0)
        arguments << QStringLiteral("-ss") << QString::number(start, 'f', 3);
    if (end > start)
        arguments << QStringLiteral("-t") << QString::number(end - start, 'f', 3);
    arguments << QStringLiteral("-i") << QStringLiteral("file:") + path << QStringLiteral("-map") << QStringLiteral("0:a:0")
              << QStringLiteral("-ac") << QStringLiteral("1") << QStringLiteral("-ar") << QString::number(Spectrum::kRate)
              << QStringLiteral("-f") << QStringLiteral("s16le") << QStringLiteral("-");
    m_process = new QProcess(this);
    m_process->setChildProcessModifier([] { [[maybe_unused]] const int result = ::nice(10); });
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    m_process->setReadChannel(QProcess::StandardOutput);
    connect(m_process, &QProcess::readyRead, this, &Rhythm::take);
    connect(m_process, &QProcess::finished, this, &Rhythm::take);
    m_process->start(QStringLiteral("ffmpeg"), arguments, QIODevice::ReadOnly);
}

void Rhythm::take()
{
    if (!m_process)
        return;
    m_spectrum.feed(m_process->read(kPiece & ~qint64(1)));
    if (m_process->bytesAvailable() > 1)
        QMetaObject::invokeMethod(this, &Rhythm::take, Qt::QueuedConnection); // 間に、画面を描かせる
    else if (m_process->state() == QProcess::NotRunning)
        emit read();
}

QVector4D Rhythm::part(int from) const
{
    return {m_levels[size_t(from)], m_levels[size_t(from) + 1], m_levels[size_t(from) + 2], m_levels[size_t(from) + 3]};
}

void Rhythm::advance(double seconds, double position, bool playing)
{
    seconds = std::clamp(seconds, 0.0, 0.1);
    if (playing)
        m_clock += seconds;
    if (position != m_told) {
        // 少しのずれは、目立たないように寄せていく。大きければ、飛んだ
        const double off = position - m_clock;
        m_clock += std::abs(off) > 0.25 || m_told < 0 ? off : off * 0.15;
        m_told = position;
    }

    Spectrum::Levels wanted{};
    m_idle += seconds;
    if (playing && m_clock <= m_spectrum.length()) {
        wanted = m_spectrum.at(m_clock);
        const float most = *std::max_element(wanted.cbegin(), wanted.cend());
        m_peak = most > m_peak ? m_peak + (most - m_peak) * toward(seconds, 0.1)
                               : std::max(0.35f, m_peak + (most - m_peak) * toward(seconds, 6));
        for (float &level : wanted)
            level = std::pow(std::min(1.f, level / m_peak), 2.2f); // 強い所と弱い所の差を見えやすくする
    } else if (playing) {
        for (size_t i = 0; i < wanted.size(); ++i)
            wanted[i] = 0.28f + 0.16f * float(std::sin(m_idle * (0.7 + 0.13 * double(i)) + double(i) * 1.7));
    }

    // 上がる時は速く、下がる時はゆっくり
    float rest = 0;
    for (size_t i = 0; i < wanted.size(); ++i) {
        m_levels[i] += (wanted[i] - m_levels[i]) * toward(seconds, wanted[i] > m_levels[i] ? 0.02 : 0.12);
        rest = std::max(rest, m_levels[i]);
    }
    const auto mean = [this](int from, int to) {
        float sum = 0;
        for (int i = from; i < to; ++i)
            sum += m_levels[size_t(i)];
        return sum / float(to - from);
    };
    const float bass = mean(0, 4);
    const float struck = std::clamp((bass - m_calm - 0.12f) * 4, 0.f, 1.f);
    m_calm += (bass - m_calm) * toward(seconds, 0.25);
    const float beat = std::max(struck, m_pulse.w() * (1 - toward(seconds, 0.14)));
    m_pulse = {bass, mean(4, 10), mean(10, 16), beat};
    m_flow += seconds * double((playing ? 0.35f : 0.f) + 1.3f * mean(0, 16) + 0.5f * beat);
    emit moved();

    const bool still = !playing && rest < 0.004f && beat < 0.004f;
    if (std::exchange(m_still, still) != still)
        emit stillChanged();
}
