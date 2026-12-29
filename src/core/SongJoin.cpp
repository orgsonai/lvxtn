#include "SongJoin.h"

#include "Loudness.h"

#include <algorithm>
#include <cmath>

namespace SongJoin {

namespace {

constexpr double kClick = 0.005; // 途中で切った所の「プチッ」を防ぐ

QString number(double value)
{
    return QString::number(value, 'f', 6);
}

int indexOf(const QList<Clip> &clips, int id)
{
    return int(std::find_if(clips.cbegin(), clips.cend(), [id](const Clip &c) { return c.id == id; }) - clips.cbegin());
}

QList<int> laneOf(const QList<Clip> &clips, int lane)
{
    QList<int> rows;
    for (int i = 0; i < clips.size(); ++i) {
        if (clips[i].lane == lane)
            rows << i;
    }
    return rows;
}

} // namespace

QList<Clip> settled(QList<Clip> clips)
{
    QList<const Clip *> last(kLanes, nullptr);
    for (Clip &clip : clips) {
        clip.lane = std::clamp(clip.lane, 0, kLanes - 1);
        const Clip *before = last[clip.lane];
        const double least = before ? -std::min({before->length() / 2, clip.length() / 2, kDeepest}) : 0;
        clip.gap = std::clamp(clip.gap, least, kWidest);
        last[clip.lane] = &clip;
    }
    return clips;
}

QList<Place> places(const QList<Clip> &clips)
{
    QList<Place> all(clips.size());
    QList<int> last(kLanes, -1);
    for (int i = 0; i < clips.size(); ++i) {
        const int before = last[clips[i].lane];
        all[i].at = (before < 0 ? 0 : all[before].end) + clips[i].gap;
        all[i].end = all[i].at + clips[i].length();
        if (before >= 0 && clips[i].gap < 0)
            all[i].in = all[before].out = -clips[i].gap;
        last[clips[i].lane] = i;
    }
    return all;
}

double lengthOf(const QList<Clip> &clips)
{
    double end = 0;
    for (const Place &place : places(clips))
        end = std::max(end, place.end);
    return end;
}

bool overlaps(const QList<Clip> &clips)
{
    QList<Place> all = places(clips);
    std::sort(all.begin(), all.end(), [](const Place &a, const Place &b) { return a.at < b.at; });
    double end = 0;
    for (const Place &place : std::as_const(all)) {
        if (place.at < end - 0.0005)
            return true;
        end = std::max(end, place.end);
    }
    return false;
}

QList<Clip> swapped(QList<Clip> clips, int id, int by)
{
    const int row = indexOf(clips, id);
    if (row == clips.size())
        return clips;
    const QList<int> lane = laneOf(clips, clips[row].lane);
    const qsizetype other = lane.indexOf(row) + by;
    if (by == 0 || other < 0 || other >= lane.size())
        return clips;
    std::swap(clips[row], clips[lane[other]]);
    std::swap(clips[row].gap, clips[lane[other]].gap);
    return settled(clips);
}

Moved moved(const QList<Clip> &clips, int id, int lane, double at, double snap)
{
    Moved result{clips, {}, 0};
    const int row = indexOf(clips, id);
    if (row == clips.size())
        return result;
    lane = std::clamp(lane, 0, kLanes - 1);
    at = std::max(0.0, at);
    const QList<Place> all = places(clips);
    const Clip clip = clips[row];
    const double middle = at + clip.length() / 2;
    const auto near = [snap](double gap) { return std::abs(gap) < snap ? 0 : gap; };

    if (lane == clip.lane) {
        const QList<int> rows = laneOf(clips, lane);
        const qsizetype old = rows.indexOf(row);
        const auto now = std::count_if(rows.cbegin(), rows.cend(), [&](int i) { return i != row && (all[i].at + all[i].end) / 2 < middle; });
        if (now != old) { // 順番だけを変える。間は、場所に付いている
            const int step = now > old ? 1 : -1;
            for (qsizetype i = old; i != now; i += step)
                result.clips = swapped(result.clips, id, step);
            result.what = QStringLiteral("order");
        } else {
            result.clips[row].gap = near(clip.gap + at - all[row].at);
            result.clips = settled(result.clips);
            if (std::abs(result.clips[row].gap - clip.gap) > 0.0005)
                result.what = QStringLiteral("gap");
        }
    } else {
        // 抜けた段は詰まる。入る段では、後ろの曲をなるべく動かさない
        result.clips.removeAt(row);
        const QList<Place> rest = places(result.clips);
        const QList<int> rows = laneOf(result.clips, lane);
        qsizetype place = 0;
        while (place < rows.size() && (rest[rows[place]].at + rest[rows[place]].end) / 2 < middle)
            ++place;
        Clip put = clip;
        put.lane = lane;
        const double before = place > 0 ? rest[rows[place - 1]].end : 0;
        put.gap = std::max(0.0, near(at - before));
        if (place < rows.size()) {
            const int next = rows[place];
            result.clips[next].gap = std::max(0.0, rest[next].at - (before + put.gap + put.length()));
            result.clips.insert(next, put);
        } else {
            result.clips << put;
        }
        result.clips = settled(result.clips);
        result.what = QStringLiteral("lane");
    }
    result.gap = result.clips[indexOf(result.clips, id)].gap;
    return result;
}

Render render(const QList<Clip> &clips, const QList<Song> &songs, int rate, bool mono, bool guard, double from, double to)
{
    const auto point = [rate](double seconds) { return qint64(std::llround(seconds * rate)); };
    const QList<Place> all = places(clips);
    const qint64 first = point(from);
    const qint64 last = point(to > 0 ? to : lengthOf(clips));

    // 重なるものは別の列に分ける。1 列の中は、無音を挟んで続けるだけなので、曲が増えても重くならない
    struct Track {
        qint64 end = 0;
        QStringList parts;
    };
    QList<Track> tracks;
    QList<int> order;
    for (int i = 0; i < clips.size(); ++i)
        order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return all[a].at < all[b].at; });

    Render result;
    int inputs = 0;
    for (const int i : std::as_const(order)) {
        const Clip &clip = clips[i];
        const Place &place = all[i];
        const qint64 begin = point(place.at);
        const qint64 size = point(place.end) - begin;
        const qint64 a = std::max(begin, first);
        const qint64 b = std::min(begin + size, last);
        if (a >= b)
            continue;
        const qint64 skip = a - begin;
        // 少し手前から読む。圧縮された曲は、読み始めの一瞬が正しい音にならない
        const double at = songs[clip.song].start + clip.from + double(skip) / rate;
        const double early = std::min(at, 0.5);
        if (at - early > 0)
            result.inputs << QStringLiteral("-ss") << number(at - early);
        result.inputs << QStringLiteral("-t") << number(early + double(b - a) / rate + 0.1) << QStringLiteral("-i")
                      << QStringLiteral("file:") + songs[clip.song].path;

        QString text = QStringLiteral("[%1:a:0]aresample=%2,aformat=sample_fmts=fltp%3,asetpts=N/SR/TB,"
                                      "atrim=start_sample=%4,asetpts=N/SR/TB,apad=whole_len=%5,atrim=end_sample=%5,asetpts=(N+%6)/SR/TB")
                           .arg(inputs).arg(rate).arg(mono ? QStringLiteral(":channel_layouts=mono")
                                 // そのまま広げると 3 dB 小さくなる。両側に同じ音を置く
                                 : songs[clip.song].mono ? QStringLiteral(",pan=stereo|c0=c0|c1=c0")
                                                         : QStringLiteral(":channel_layouts=stereo"))
                           .arg(point(early)).arg(b - a).arg(skip);
        if (const QString level = Loudness::filter(clip.gain, false); !level.isEmpty())
            text += QLatin1Char(',') + level;
        const double length = clip.length();
        const double in = place.in > 0 ? place.in : clip.fadeIn > 0 ? std::min(clip.fadeIn, length) : clip.from > 0 ? kClick : 0;
        const double out = place.out > 0 ? place.out : clip.fadeOut > 0 ? std::min(clip.fadeOut, length)
                         : clip.to < songs[clip.song].length - 0.001 ? kClick : 0; // 最後まで使うなら、続く曲へ切れ目なくつなぐ
        // 入れ替わる所は、真ん中がへこまない曲線
        const auto curve = [](bool cross) { return cross ? QStringLiteral("qsin") : QStringLiteral("tri"); };
        if (in > 0)
            text += QStringLiteral(",afade=t=in:d=%1:curve=%2").arg(number(in), curve(place.in > 0));
        if (out > 0)
            text += QStringLiteral(",afade=t=out:st=%1:d=%2:curve=%3").arg(number(length - out), number(out), curve(place.out > 0));
        text += QStringLiteral(",asetpts=N/SR/TB");

        auto track = std::find_if(tracks.begin(), tracks.end(), [&](const Track &t) { return t.end <= a - first; });
        if (track == tracks.end())
            track = tracks.insert(tracks.end(), Track());
        if (const qint64 blank = a - first - track->end; blank > 0)
            text += QStringLiteral(",adelay=%1S:all=1").arg(blank);
        track->end = b - first;
        const QString name = QStringLiteral("[c%1]").arg(inputs++);
        track->parts << name;
        result.graph += text + name + QLatin1Char(';');
    }

    QString end = QStringLiteral("apad=whole_len=%1,atrim=end_sample=%1[out]").arg(last - first);
    if (guard)
        end.prepend(QStringLiteral("alimiter=level=0:latency=1:attack=5:release=100:limit=0.891251,"));
    if (tracks.isEmpty()) {
        result.graph = QStringLiteral("anullsrc=r=%1:cl=%2,").arg(rate).arg(mono ? QStringLiteral("mono") : QStringLiteral("stereo")) + end;
        return result;
    }
    for (int i = 0; i < tracks.size(); ++i) {
        result.graph += tracks[i].parts.join(QString()) + QStringLiteral("concat=n=%1:v=0:a=1").arg(tracks[i].parts.size());
        result.graph += tracks.size() == 1 ? QStringLiteral(",") : QStringLiteral("[t%1];").arg(i);
    }
    if (tracks.size() > 1) {
        for (int i = 0; i < tracks.size(); ++i)
            result.graph += QStringLiteral("[t%1]").arg(i);
        result.graph += QStringLiteral("amix=inputs=%1:duration=longest:dropout_transition=0:normalize=0,").arg(tracks.size());
    }
    result.graph += end;
    return result;
}

} // namespace SongJoin
