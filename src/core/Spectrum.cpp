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

Spectrum::Wave Spectrum::wave(double seconds) const
{
    Wave wave{};
    qsizetype from = qsizetype(seconds * kRate / kThin);
    if (from < 0 || from + kPoints * 2 >= m_wave.size())
        return wave;
    for (qsizetype i = from; i < from + kPoints; ++i) {
        if (m_wave[i] < 0 && m_wave[i + 1] >= 0) {
            from = i;
            break;
        }
    }
    for (int i = 0; i < kPoints; ++i)
        wave[size_t(i)] = float(static_cast<signed char>(m_wave[from + i])) / 128;
    return wave;
}
