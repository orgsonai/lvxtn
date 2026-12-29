#include "Rhythm.h"

#include "Midi.h"
#include "MidiRenderer.h"
#include "Remote.h"

#include <QFileInfo>

#include <QProcess>
#include <QRandomGenerator>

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
    m_shots.fill(-1);
    connect(&MidiRenderer::instance(), &MidiRenderer::finished, this, [this](const QString &path, const QString &reason) {
        if (path != m_waitMidi || !reason.isEmpty())
            return;
        m_song.clear();
        open(path, m_waitRange.first, m_waitRange.second);
    });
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
    m_sinceTempo = 1;
    // http の曲は、同じものを 2 度受け取ることになるので読まない
    if (path.isEmpty() || Remote::isAddress(path))
        return;
    // MIDI は音にしたものを読む。まだ無ければ、できてから
    const QString sound = Midi::source(path);
    m_waitMidi.clear();
    if (Midi::isMidi(path) && sound == path) {
        m_waitMidi = QFileInfo(path).absoluteFilePath();
        m_waitRange = {start, end};
        return;
    }
    QStringList arguments{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin")};
    if (start > 0)
        arguments << QStringLiteral("-ss") << QString::number(start, 'f', 3);
    if (end > start)
        arguments << QStringLiteral("-t") << QString::number(end - start, 'f', 3);
    arguments << QStringLiteral("-i") << QStringLiteral("file:") + sound << QStringLiteral("-map") << QStringLiteral("0:a:0")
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

QMatrix4x4 Rhythm::pack(const float *values)
{
    QMatrix4x4 matrix;
    std::copy_n(values, 16, matrix.data());
    return matrix;
}

void Rhythm::launch(double seconds, bool playing)
{
    constexpr float life = kClimb + 3;
    for (size_t i = 0; i < 8; ++i) {
        if (m_shots[i] >= 0 && (m_shots[i] += float(seconds)) > life)
            m_shots[i] = -1;
    }
    m_sinceShot += seconds;
    if (!playing)
        return;
    int count = 0;
    float strength = 0.3f;
    const double ahead = m_clock + kClimb;
    if (ahead <= m_spectrum.length()) {
        const float rise = m_spectrum.rise(ahead);
        if (rise > m_riseCalm * 1.7f + 0.035f && m_sinceShot > 0.28) {
            strength = std::clamp((rise - m_riseCalm) * 4, 0.f, 1.f);
            count = strength > 0.8f ? 3 : strength > 0.5f ? 2 : 1;
        }
        m_riseCalm += (rise - m_riseCalm) * toward(seconds, 0.5);
    }
    if (count == 0 && m_sinceShot > (m_clock > m_spectrum.length() ? 1.1 : 2.2))
        count = 1; // 静かな所や、中身が分からない間も、ときどき上げる
    if (count > 0)
        m_sinceShot = 0;
    for (size_t i = 0; i < 8 && count > 0; ++i) {
        if (m_shots[i] >= 0 && m_shots[i] < kClimb + 2)
            continue; // まだよく見えている
        m_shots[i] = 0;
        m_shots[i + 8] = std::floor(strength * 9) + float(QRandomGenerator::global()->bounded(0.98));
        --count;
    }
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
    for (size_t i = 0; i < m_crest.size(); ++i) {
        m_crestAge[i] += float(seconds);
        if (m_levels[i] >= m_crest[i])
            m_crestAge[i] = 0;
        m_crest[i] = std::max(m_levels[i], m_crest[i] - (m_crestAge[i] > 0.35f ? float(seconds) * 0.55f : 0));
        rest = std::max(rest, m_crest[i]);
    }

    const bool known = m_clock <= m_spectrum.length();
    Spectrum::Wave shape = playing && known ? m_spectrum.wave(m_clock, m_wave) : Spectrum::Wave{};
    if (playing && !known) {
        for (size_t i = 0; i < shape.size(); ++i)
            shape[i] = 0.25f * float(std::sin(double(i) * 0.21 + m_idle * 3) * std::sin(double(i) * 0.05 + m_idle));
    }
    float highest = 0;
    for (const float value : shape)
        highest = std::max(highest, std::abs(value));
    m_waveTop = std::max({0.08f, highest, m_waveTop - (m_waveTop - highest) * toward(seconds, 3)});
    // 今出ている形に似た所を選んであるので、細かい形を残したまま、短くなじませるだけで飛び跳ねない
    for (size_t i = 0; i < m_wave.size(); ++i) {
        const float smooth = (shape[i ? i - 1 : 0] + 2 * shape[i] + shape[std::min(i + 1, shape.size() - 1)]) / 4;
        m_wave[i] += (smooth / m_waveTop - m_wave[i]) * toward(seconds, playing ? 0.045 : 0.12);
    }
    for (size_t i = 0; i < m_haze.size(); ++i) {
        float most = 0;
        for (size_t k = i * 4; k < i * 4 + 4; ++k)
            most = std::max(most, std::abs(m_wave[k]));
        m_haze[i] += (most - m_haze[i]) * toward(seconds, most > m_haze[i] ? 0.15 : 0.6);
        rest = std::max(rest, m_haze[i]);
    }
    // BPM は 1 秒ごとに調べ直し、速さはゆっくり寄せる
    m_sinceTempo += seconds;
    if (playing && m_sinceTempo >= 1) {
        m_sinceTempo = 0;
        m_tempo = m_spectrum.tempo(m_clock);
    }
    // 速さは、その場面の盛り上がりで決める。曲は先に読んであるので、少し先を見て、場面の変わり目で一緒に変わる。
    // BPM は曲全体の速さに少しだけ効かせる
    const double base = m_tempo > 0 ? std::clamp(std::pow(m_tempo / 110, 0.5), 0.85, 1.2) : 1.0;
    // 酔わないように、速さはゆっくり変える。変わる量に上限を付け、打った音で前へ出ることもしない
    const double lively = known ? double(m_spectrum.lively(std::min(m_clock + 1.0, m_spectrum.length()))) : 0.4;
    const double pace = !playing ? 0 : base * (0.3 + 1.7 * std::pow(lively, 1.3));
    const double most = seconds * (playing ? 0.45 : 1.5); // 止めた時は、早めに止まる
    m_pace += std::clamp((pace - m_pace) * double(toward(seconds, 0.6)), -most, most);
    m_ride += seconds * m_pace * 2.4;
    rest = std::max(rest, float(m_pace));
    launch(seconds, playing);
    for (size_t i = 0; i < 8; ++i)
        rest = std::max(rest, m_shots[i]); // 上がった花火は、消えるまで見せる
    emit moved();

    const bool still = !playing && rest < 0.004f && beat < 0.004f;
    if (std::exchange(m_still, still) != still)
        emit stillChanged();
}
