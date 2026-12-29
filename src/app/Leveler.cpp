#include "Leveler.h"

#include "M3u.h"
#include "MediaInfo.h"
#include "Remote.h"
#include "Thumbnailer.h"
#include "TrackCache.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kSilence = -70; // これ以下は、音が無いのと同じ
constexpr double kMostDown = -40;
constexpr double kMostUp = 20; // これより上げると、雑音ばかりが大きくなる
constexpr double kWhole = 600; // 秒。これより長ければ、所々だけを測る
constexpr int kAtOnce = 4;     // 飛ばされたものを、いつまでも測らない

QString sampled(const QString &part)
{
    return part + QStringLiteral("~");
}
}

QString Leveler::Spot::part() const
{
    return M3u::Entry{{}, {}, 0, start, end, {}, {}, 0}.range();
}

Leveler::Leveler(TrackCache *cache, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
{
    m_pool.setLimit(2);
}

void Leveler::set(bool on, double target)
{
    if (on == m_on && target == m_target)
        return;
    m_on = on;
    m_target = target;
    m_last = 0;
    m_failed.clear();
    tell();
}

void Leveler::tell()
{
    ++m_revision;
    emit changed();
}

std::optional<Loudness::Track> Leveler::known(const Spot &spot) const
{
    if (const auto whole = m_cache->loudness(spot.path, spot.part()))
        return whole;
    return m_cache->loudness(spot.path, sampled(spot.part()));
}

double Leveler::gainOf(const Loudness::Track &track) const
{
    return track.lufs > kSilence ? std::clamp(m_target - track.lufs, kMostDown, kMostUp) : 0;
}

double Leveler::gain(const QString &path, double start, double end)
{
    if (!m_on || path.isEmpty())
        return 0;
    const Spot spot{path, start, end};
    if (const auto track = known(spot))
        return m_last = gainOf(*track);
    if (m_failed.contains(spot.key()))
        return 0;
    if (!m_running.contains(spot.key())) {
        // http は、頼まれていない読み方をしない。丸ごと取り寄せになる場所も測らない
        if (Remote::isAddress(path) || !QFileInfo(path).isFile() || !Thumbnailer::partly(path))
            return 0;
        measure(spot);
    }
    // 測れるまでは、前のものと同じだけ下げておく。上げておくと、大きい曲の頭が耳に痛い
    return std::min(0.0, m_last);
}

QVariantMap Leveler::seen(const QString &path, double start, double end) const
{
    const Spot spot{path, start, end};
    if (!path.isEmpty()) {
        if (m_running.contains(spot.key()))
            return {{QStringLiteral("state"), QStringLiteral("measuring")}};
        if (const auto track = known(spot); track && track->lufs > kSilence)
            return {{QStringLiteral("state"), QStringLiteral("known")}, {QStringLiteral("lufs"), track->lufs},
                    {QStringLiteral("gain"), gainOf(*track)}};
    }
    return {{QStringLiteral("state"), QStringLiteral("none")}};
}

QStringList Leveler::sampleArguments(const QString &path, double start, double length, int pieces, double each)
{
    QStringList arguments{QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-nostats")};
    QString graph;
    for (int i = 0; i < pieces; ++i) {
        const double at = start + length * (i + 0.5) / pieces - each / 2;
        arguments << QStringLiteral("-ss") << QString::number(at, 'f', 2) << QStringLiteral("-t") << QString::number(each, 'f', 2)
                  << QStringLiteral("-i") << QStringLiteral("file:") + path;
        graph += QStringLiteral("[%1:a:0]").arg(i);
    }
    graph += QStringLiteral("concat=n=%1:v=0:a=1,ebur128=peak=true:framelog=quiet[out]").arg(pieces);
    return arguments << QStringLiteral("-filter_complex") << graph << QStringLiteral("-map") << QStringLiteral("[out]")
                     << QStringLiteral("-f") << QStringLiteral("null") << QStringLiteral("-");
}

void Leveler::measure(const Spot &spot)
{
    while (m_order.size() >= kAtOnce) {
        const QString oldest = m_order.takeFirst();
        m_pool.cancel(m_running.take(oldest));
    }
    m_order << spot.key();
    if (spot.end > spot.start) { // 分けた曲は、長さが分かっている
        listen(spot, MediaInfo::loudnessArguments(spot.path, spot.start, spot.end), spot.part());
        return;
    }
    const int id = m_pool.add(this, QStringLiteral("ffprobe"),
        {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"), QStringLiteral("format=duration"),
         QStringLiteral("-of"), QStringLiteral("csv=p=0"), QStringLiteral("file:") + spot.path},
        [this, spot](const TaskPool::Result &result) {
            const double length = result.output.trimmed().toDouble() - spot.start;
            if (!result.ok) {
                finish(spot, false);
            } else if (length > kWhole) {
                // ネットワーク上のものは、再生に使う通信を減らさないよう、少なめに読む
                const bool away = Remote::away(spot.path);
                listen(spot, sampleArguments(spot.path, spot.start, length, away ? 10 : 24, away ? 3 : 5), sampled(spot.part()));
            } else {
                listen(spot, MediaInfo::loudnessArguments(spot.path, spot.start, spot.end), spot.part());
            }
        });
    m_running.insert(spot.key(), id);
}

void Leveler::listen(const Spot &spot, const QStringList &arguments, const QString &part)
{
    const int id = m_pool.add(this, QStringLiteral("ffmpeg"), arguments, [this, spot, part](const TaskPool::Result &result) {
        const auto track = result.ok ? MediaInfo::parseLoudness(result.log) : std::nullopt;
        if (track) {
            m_cache->setLoudness(spot.path, *track, part);
            m_cache->save();
        }
        finish(spot, track.has_value());
    });
    m_running.insert(spot.key(), id);
}

void Leveler::finish(const Spot &spot, bool ok)
{
    m_running.remove(spot.key());
    m_order.removeAll(spot.key());
    if (!ok)
        m_failed.insert(spot.key());
    tell();
}
