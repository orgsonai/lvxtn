#include "Loudness.h"

#include <QHash>

#include <algorithm>
#include <utility>
#include <cmath>

namespace Loudness {

namespace {

bool measured(const Track &track)
{
    return std::isfinite(track.lufs) && std::isfinite(track.truePeak) && track.lufs > -70.0;
}

} // namespace

Plan plan(const QList<Track> &tracks, const Options &options)
{
    Plan result;
    result.gains.fill(0.0, tracks.size());

    // アルバムは、中の曲の平均を 1 つの大きさとして扱う
    QHash<int, std::pair<double, int>> albums;
    double sum = 0;
    int count = 0;
    for (const Track &track : tracks) {
        if (!measured(track))
            continue;
        sum += track.lufs;
        ++count;
        if (options.keepAlbums && track.album >= 0) {
            auto &album = albums[track.album];
            album.first += track.lufs;
            ++album.second;
        }
    }
    if (count == 0)
        return result;

    const double wanted = options.target.value_or(sum / count);
    double excess = 0;
    for (qsizetype i = 0; i < tracks.size(); ++i) {
        const Track &track = tracks.at(i);
        if (!measured(track))
            continue;
        double level = track.lufs;
        if (options.keepAlbums && track.album >= 0) {
            const auto album = albums.value(track.album);
            level = album.first / album.second;
        }
        result.gains[i] = wanted - level;
        // もともと上限を超えている曲を下げるのは、上げたことで割れる分とは別。
        // 動かさない・下げる曲のために、全曲を巻き込んで下げない
        if (result.gains[i] > 0)
            excess = std::max(excess, std::min(result.gains[i], track.truePeak + result.gains[i] - options.ceiling));
    }

    for (qsizetype i = 0; i < tracks.size(); ++i) {
        if (measured(tracks.at(i)))
            result.gains[i] -= excess;
    }
    result.lowered = excess;
    result.target = wanted - excess;
    return result;
}

QString filter(double gain, bool guard)
{
    if (std::abs(gain) < 0.05)
        return {};
    QString text = QStringLiteral("volume=%1dB").arg(QString::number(gain, 'f', 2));
    if (guard && gain > 0) // 0.891251 は -1 dB
        text += QStringLiteral(",alimiter=level=0:latency=1:attack=5:release=100:limit=0.891251");
    return text;
}

} // namespace Loudness
