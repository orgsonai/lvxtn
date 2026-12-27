#include "Spectrum.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <utility>
#include <vector>

namespace {

using Complex = std::complex<float>;

// 音の波を、高さごとの強さに分ける（FFT）。長さは 2 の累乗
void transform(std::vector<Complex> &data)
{
    const size_t n = data.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
    for (size_t size = 2; size <= n; size *= 2) {
        const float turn = -2 * std::numbers::pi_v<float> / float(size);
        const Complex step(std::cos(turn), std::sin(turn));
        for (size_t from = 0; from < n; from += size) {
            Complex w(1);
            for (size_t i = 0; i < size / 2; ++i) {
                const Complex a = data[from + i];
                const Complex b = data[from + i + size / 2] * w;
                data[from + i] = a + b;
                data[from + i + size / 2] = a - b;
                w *= step;
            }
        }
    }
}

} // namespace

void Spectrum::clear()
{
    m_rest.clear();
    m_frames.clear();
    m_wave.clear();
    m_sum = m_summed = 0;
}

void Spectrum::feed(const QByteArray &samples)
{
    // 1 つ目の区切りの真ん中が、曲の頭になるようにする
    if (m_rest.isEmpty() && m_frames.isEmpty())
        m_rest.fill('\0', kWindow);
    m_rest += samples;
    for (qsizetype i = 0; i + 1 < samples.size(); i += 2) {
        m_sum += qFromLittleEndian<qint16>(samples.constData() + i);
        if (++m_summed == kThin) {
            m_wave += char(m_sum / kThin / 256);
            m_sum = m_summed = 0;
        }
    }
    qsizetype used = 0;
    const QByteArray all = std::exchange(m_rest, {});
    for (; all.size() - used >= kWindow * 2; used += kStep * 2) {
        m_rest = QByteArray::fromRawData(all.constData() + used, kWindow * 2);
        measure();
    }
    m_rest = all.mid(used);
}

void Spectrum::measure()
{
    static const std::array<float, kWindow> window = [] {
        std::array<float, kWindow> shape{};
        for (int i = 0; i < kWindow; ++i)
            shape[i] = 0.5f - 0.5f * std::cos(2 * std::numbers::pi_v<float> * float(i) / (kWindow - 1));
        return shape;
    }();
    // 40 Hz から 10 kHz までを、耳の感じ方に合わせて同じ比で分ける
    static const std::array<int, kBands + 1> edges = [] {
        std::array<int, kBands + 1> bins{};
        for (int i = 0; i <= kBands; ++i)
            bins[i] = std::max(i + 1, int(std::lround(40 * std::pow(250.0, double(i) / kBands) * kWindow / kRate)));
        return bins;
    }();

    std::vector<Complex> data(kWindow);
    for (int i = 0; i < kWindow; ++i)
        data[size_t(i)] = float(qFromLittleEndian<qint16>(m_rest.constData() + i * 2)) / 32768 * window[size_t(i)];
    transform(data);
    for (int band = 0; band < kBands; ++band) {
        float most = 0;
        for (int bin = edges[size_t(band)]; bin < std::max(edges[size_t(band)] + 1, edges[size_t(band) + 1]); ++bin)
            most = std::max(most, std::abs(data[size_t(bin)]));
        // 高い音ほど、もともと弱い。同じくらいに見えるよう、段ごとに持ち上げる
        const float loud = 20 * std::log10(most / (kWindow / 4) + 1e-6f) + float(band) * 1.6f;
        m_frames += char(uchar(std::clamp((loud + 66) / 66, 0.f, 1.f) * 255));
    }
}

Spectrum::Levels Spectrum::at(double seconds) const
{
    Levels levels{};
    const qsizetype count = m_frames.size() / kBands;
    const double place = seconds / kStepSeconds;
    if (count == 0 || place < 0 || place > double(count))
        return levels;
    const qsizetype from = std::min(qsizetype(place), count - 1);
    const qsizetype to = std::min(from + 1, count - 1);
    const float part = float(place - double(from));
    for (int band = 0; band < kBands; ++band) {
        const float a = float(uchar(m_frames[from * kBands + band])) / 255;
        const float b = float(uchar(m_frames[to * kBands + band])) / 255;
        levels[size_t(band)] = a + (b - a) * std::min(part, 1.f);
    }
    return levels;
}

float Spectrum::rise(double seconds) const
{
    const Levels now = at(seconds), before = at(seconds - 0.05);
    float sum = 0;
    for (size_t i = 0; i < now.size(); ++i)
        sum += std::max(0.f, now[i] - before[i]) * (i < 4 ? 1.6f : 1.f);
    return seconds < 0.05 ? 0 : sum / kBands;
}

double Spectrum::tempo(double seconds) const
{
    const double from = std::max(0.0, seconds - 6), to = std::min(length(), from + 12);
    const int count = int((to - from) / kStepSeconds);
    if (count < int(4 / kStepSeconds))
        return 0;
    std::vector<double> hits(static_cast<size_t>(count));
    double mean = 0;
    for (int i = 0; i < count; ++i)
        mean += hits[size_t(i)] = rise(from + i * kStepSeconds);
    mean /= count;
    double all = 0;
    for (double &hit : hits) {
        hit -= mean;
        all += hit * hit;
    }
    if (all / count < 1e-6)
        return 0;
    // ずらして重ねた時に、一番よく合う間隔が 1 拍
    const auto same = [&](int lag) {
        double sum = 0;
        for (int i = lag; i < count; ++i)
            sum += hits[size_t(i)] * hits[size_t(i - lag)];
        return sum / all * count / (count - lag);
    };
    constexpr int shortest = 15, longest = 60; // BPM 200〜50
    std::array<double, longest + 2> score{};
    int best = 0;
    for (int lag = shortest - 1; lag <= longest + 1; ++lag) {
        // 倍や半分とも合うので、よくある速さ（120 あたり）に近い方を選ぶ
        const double away = std::log2(60 / (lag * kStepSeconds) / 120);
        score[size_t(lag)] = (same(lag) + 0.5 * std::max(same(lag * 2 - 1), std::max(same(lag * 2), same(lag * 2 + 1)))) * std::exp(-away * away / 1.4);
        if (lag >= shortest && lag <= longest && (!best || score[size_t(lag)] > score[size_t(best)]))
            best = lag;
    }
    if (score[size_t(best)] < 0.15)
        return 0;
    // 0.02 秒より細かい所は、両隣の合い方から決める
    const double a = score[size_t(best) - 1], b = score[size_t(best)], c = score[size_t(best) + 1];
    const double part = a + c < 2 * b ? std::clamp(0.5 * (a - c) / (a - 2 * b + c), -0.5, 0.5) : 0;
    return 60 / ((best + part) * kStepSeconds);
}

Spectrum::Wave Spectrum::wave(double seconds, const Wave &like) const
{
    Wave wave{};
    qsizetype from = qsizetype(seconds * kRate / kThin);
    if (from < 0 || from + kPoints * 3 >= m_wave.size())
        return wave;
    const auto value = [this](qsizetype i) { return float(static_cast<signed char>(m_wave[i])) / 128; };
    double best = 0;
    qsizetype alike = -1;
    for (qsizetype start = from; start < from + kPoints * 2; ++start) {
        double same = 0, size = 1e-6;
        for (int i = 0; i < kPoints; ++i) {
            const double v = value(start + i);
            same += v * like[size_t(i)];
            size += v * v;
        }
        if (same > 0 && same * same / size > best) {
            best = same * same / size;
            alike = start;
        }
    }
    if (alike >= 0)
        from = alike;
    else for (qsizetype i = from; i < from + kPoints; ++i) {
        if (m_wave[i] < 0 && m_wave[i + 1] >= 0) {
            from = i;
            break;
        }
    }
    for (int i = 0; i < kPoints; ++i)
        wave[size_t(i)] = value(from + i);
    return wave;
}
