#include "Equalizer.h"

#include "Preferences.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

struct Preset {
    const char *id;
    QString label;
    QList<double> gains;
};

const QList<Preset> &table()
{
    static const QList<Preset> presets{
        {"flat", Equalizer::tr("平ら"), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        {"bass", Equalizer::tr("低い音を強く"), {5, 5, 4, 2, 0, 0, 0, 0, 0, 0}},
        {"treble", Equalizer::tr("高い音を強く"), {0, 0, 0, 0, 0, 0, 2, 3, 4, 5}},
        {"voice", Equalizer::tr("声をはっきり"), {-4, -3, -2, 0, 1, 3, 4, 3, 1, 0}},
        {"quiet", Equalizer::tr("小さい音量で聴く"), {6, 5, 3, 1, 0, 0, 0, 1, 3, 4}},
        {"soft", Equalizer::tr("高い音をやわらかく"), {0, 0, 0, 0, 0, 0, -1, -2, -4, -5}},
    };
    return presets;
}

const QString kOn = QStringLiteral("eq.on");
const QString kGains = QStringLiteral("eq.gains");

} // namespace

const QList<double> &Equalizer::bands()
{
    static const QList<double> bands{31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    return bands;
}

Equalizer::Equalizer(Preferences *preferences, QObject *parent)
    : QObject(parent)
    , m_preferences(preferences)
{
    read();
    // 設定の読み込みで替わることもある
    connect(preferences, &Preferences::changed, this, [this](const QString &key) {
        if (key == kOn || key == kGains) {
            read();
            emit changed();
        }
    });
}

void Equalizer::read()
{
    m_gains.fill(0, bands().size());
    const QStringList parts = m_preferences->value(kGains).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (qsizetype i = 0; i < std::min(parts.size(), m_gains.size()); ++i) {
        const double gain = parts[i].toDouble(); // 数でなければ 0
        m_gains[i] = std::isfinite(gain) ? std::clamp(gain, -kMost, kMost) : 0;
    }
}

void Equalizer::store(const QList<double> &gains)
{
    QStringList parts;
    for (const double gain : gains)
        parts << QString::number(gain, 'f', 1);
    m_preferences->set(kGains, parts.join(QLatin1Char(',')));
}

bool Equalizer::on() const
{
    return m_preferences->value(kOn).toBool();
}

void Equalizer::setOn(bool on)
{
    m_preferences->set(kOn, on);
}

QVariantList Equalizer::gainList() const
{
    return {m_gains.cbegin(), m_gains.cend()};
}

void Equalizer::setGain(int band, double gain)
{
    if (band < 0 || band >= m_gains.size())
        return;
    QList<double> gains = m_gains;
    gains[band] = std::clamp(gain, -kMost, kMost);
    store(gains);
}

void Equalizer::use(const QString &preset)
{
    for (const Preset &one : table()) {
        if (preset == QLatin1String(one.id))
            store(one.gains);
    }
}

QString Equalizer::preset() const
{
    for (const Preset &one : table()) {
        if (one.gains == m_gains)
            return QString::fromLatin1(one.id);
    }
    return {};
}

QStringList Equalizer::labels() const
{
    QStringList labels;
    for (const double band : bands())
        labels << (band < 1000 ? QStringLiteral("%1 Hz").arg(band) : QStringLiteral("%1 kHz").arg(band / 1000));
    return labels;
}

QVariantList Equalizer::presets() const
{
    QVariantList list;
    for (const Preset &one : table())
        list << QVariantMap{{QStringLiteral("value"), QString::fromLatin1(one.id)}, {QStringLiteral("label"), one.label}};
    return list;
}

double Equalizer::response(const QList<double> &gains, double frequency)
{
    // FFmpeg の equalizer（幅 1 オクターブ）と同じ式
    constexpr double rate = 48000;
    constexpr double pi = std::numbers::pi;
    const double w = 2 * pi * frequency / rate;
    double total = 0;
    for (qsizetype i = 0; i < std::min(gains.size(), bands().size()); ++i) {
        const double a = std::pow(10, gains[i] / 40);
        const double w0 = 2 * pi * bands()[i] / rate;
        const double alpha = std::sin(w0) * std::sinh(std::log(2.0) / 2 * w0 / std::sin(w0));
        const auto power = [&](double side) { // |1+side + (-2cos w0)z^-1 + (1-side)z^-2|^2
            const double re = 1 + side - 2 * std::cos(w0) * std::cos(w) + (1 - side) * std::cos(2 * w);
            const double im = 2 * std::cos(w0) * std::sin(w) - (1 - side) * std::sin(2 * w);
            return re * re + im * im;
        };
        total += 10 * std::log10(power(alpha * a) / power(alpha / a));
    }
    return total;
}

double Equalizer::headroomFor(const QList<double> &gains)
{
    double most = 0;
    for (double frequency = 20; frequency < 20000; frequency *= 1.03)
        most = std::max(most, response(gains, frequency));
    return most > 0.05 ? -std::ceil(most * 10) / 10 : 0;
}
