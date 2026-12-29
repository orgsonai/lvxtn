#include "SongCut.h"

#include <QStringList>

#include <algorithm>
#include <cmath>

namespace SongCut {

namespace {
constexpr double kShortest = 0.05; // これより短い残りは、音として意味が無い
constexpr double kReach = 0.25;    // 合う所を探す幅
constexpr double kWindow = 0.06;   // 比べる長さの半分
constexpr double kClick = 0.005;   // 曲の途中で始めたり終えたりする時の「プチッ」を防ぐ

QString seconds(double value)
{
    return QString::number(value, 'f', 6);
}
}

QList<Range> add(QList<Range> cuts, Range cut, double length)
{
    if (cut.from > cut.to)
        std::swap(cut.from, cut.to);
    cut.from = std::clamp(cut.from, 0.0, length);
    cut.to = std::clamp(cut.to, 0.0, length);
    if (cut.to <= cut.from)
        return cuts;
    cuts << cut;
    std::sort(cuts.begin(), cuts.end(), [](const Range &a, const Range &b) { return a.from < b.from; });
    QList<Range> merged;
    for (const Range &one : std::as_const(cuts)) {
        if (!merged.isEmpty() && one.from - merged.last().to < kShortest)
            merged.last().to = std::max(merged.last().to, one.to);
        else
            merged << one;
    }
    if (merged.first().from < kShortest)
        merged.first().from = 0;
    if (length - merged.last().to < kShortest)
        merged.last().to = length;
    return merged;
}

QList<Range> giveBack(const QList<Range> &cuts, Range range, double length)
{
    QList<Range> result;
    for (const Range &cut : cuts) {
        if (range.to <= cut.from || range.from >= cut.to) {
            result = add(result, cut, length);
            continue;
        }
        if (range.from - cut.from >= kShortest)
            result = add(result, {cut.from, range.from}, length);
        if (cut.to - range.to >= kShortest)
            result = add(result, {range.to, cut.to}, length);
    }
    return result;
}

Seam join(const Sound &sound, Range cut, double limit, bool align)
{
    Seam seam{cut.from, cut.to, 0, 0, kClick};
    if (!sound.data || sound.count == 0)
        return seam;
    const qsizetype half = qsizetype(kWindow * sound.rate);
    const auto at = [&](double t) { return qsizetype(std::llround(t * sound.rate)); };
    const auto sample = [&](qsizetype i) { return i >= 0 && i < sound.count ? double(sound.data[i]) : 0.0; };

    const qsizetype left = at(cut.from);
    const qsizetype right = at(cut.to);
    QList<float> here(2 * half);
    double hereEnergy = 1;
    for (qsizetype i = 0; i < here.size(); ++i) {
        here[i] = float(sample(left - half + i));
        hereEnergy += double(here[i]) * here[i];
    }
    const qsizetype reach = align ? qsizetype(kReach * sound.rate) : 0;
    const qsizetype lowest = std::max(-reach, std::min<qsizetype>(0, left + 1 - right));
    const qsizetype highest = std::min(reach, std::max<qsizetype>(0, at(limit) - right));
    // 比べる所を先に取り出しておく。何千回も読むので、範囲の確かめを中でしない
    QList<float> there(highest - lowest + 2 * half);
    for (qsizetype i = 0; i < there.size(); ++i)
        there[i] = float(sample(right + lowest - half + i));
    double energy = 1;
    for (qsizetype i = 0; i < 2 * half; ++i)
        energy += double(there[i]) * there[i];
    double best = -2;
    for (qsizetype step = lowest; step <= highest; ++step) {
        const float *a = here.constData();
        const float *b = there.constData() + (step - lowest);
        float sum = 0;
        for (qsizetype i = 0; i < 2 * half; ++i)
            sum += a[i] * b[i];
        const double match = sum / std::sqrt(hereEnergy * std::max(1.0, energy));
        // 同じくらい合うなら、頼まれた所に近い方
        const double score = match - 0.05 * std::abs(double(step)) / (kReach * sound.rate);
        if (score > best) {
            best = score;
            seam.match = match;
            seam.shift = double(step) / sound.rate;
        }
        if (step < highest)
            energy += double(b[2 * half]) * b[2 * half] - double(b[0]) * b[0];
    }
    seam.right = cut.to + seam.shift;
    if (align) // よく合う所は短く。合わない所は、少し長めに重ねて境目をぼかす
        seam.overlap = seam.match > 0.5 ? 0.04 : 0.08;
    return seam;
}

QList<Piece> pieces(const QList<Range> &cuts, const QList<Seam> &seams, double length)
{
    QList<Piece> result;
    double from = 0;
    double overlap = 0;
    double match = 0;
    for (qsizetype i = 0; i < cuts.size(); ++i) {
        const Seam seam = seams.value(i, Seam{cuts[i].from, cuts[i].to, 0, 0, kClick});
        if (seam.left > from)
            result << Piece{from, seam.left, result.isEmpty() ? 0 : overlap, match};
        from = seam.right;
        overlap = seam.overlap;
        match = seam.match;
    }
    if (length - from > 0.001)
        result << Piece{from, length, result.isEmpty() ? 0 : overlap, match};
    // 重ねる長さは、両側の残りより長くできない
    for (qsizetype i = 1; i < result.size(); ++i) {
        const double room = std::min(result[i - 1].to - result[i - 1].from, result[i].to - result[i].from);
        result[i].overlap = std::min(result[i].overlap, room * 0.9);
    }
    return result;
}

double lengthOf(const QList<Piece> &pieces)
{
    double sum = 0;
    for (const Piece &piece : pieces)
        sum += piece.to - piece.from;
    return sum;
}

double toResult(const QList<Piece> &pieces, double original)
{
    double sum = 0;
    for (const Piece &piece : pieces) {
        if (original < piece.from)
            return sum;
        if (original < piece.to)
            return sum + original - piece.from;
        sum += piece.to - piece.from;
    }
    return sum;
}

double toOriginal(const QList<Piece> &pieces, double result)
{
    for (const Piece &piece : pieces) {
        const double size = piece.to - piece.from;
        if (result < size)
            return piece.from + std::max(0.0, result);
        result -= size;
    }
    return pieces.isEmpty() ? 0 : pieces.last().to;
}

QString graph(const QList<Piece> &pieces, double length, double fadeIn, double fadeOut, const QString &tail)
{
    if (pieces.isEmpty())
        return {};
    const qsizetype count = pieces.size();
    // 形式によっては、頭の時刻が 0 でない。調べた時と同じに、最初の音を 0 秒とする
    QString text = QStringLiteral("[0:a:0]asetpts=N/SR/TB");
    if (count > 1) {
        text += QStringLiteral(",asplit=%1").arg(count);
        for (qsizetype i = 0; i < count; ++i)
            text += QStringLiteral("[s%1]").arg(i);
    }
    for (qsizetype i = 0; i < count; ++i) {
        const double before = pieces[i].overlap / 2;
        const double after = i + 1 < count ? pieces[i + 1].overlap / 2 : 0;
        text += count > 1 ? QStringLiteral(";[s%1]").arg(i) : QStringLiteral(",");
        text += QStringLiteral("atrim=%1:%2,asetpts=PTS-STARTPTS").arg(seconds(std::max(0.0, pieces[i].from - before)), seconds(pieces[i].to + after));
        if (count > 1)
            text += QStringLiteral("[p%1]").arg(i);
    }
    for (qsizetype i = 1; i < count; ++i) {
        // 波形が合っていれば直線で足すと大きさが変わらない。合っていなければ、真ん中がへこまない曲線にする
        const QString curve = pieces[i].match > 0.5 ? QStringLiteral("tri") : QStringLiteral("qsin");
        text += QStringLiteral(";[%1][p%2]acrossfade=d=%3:c1=%4:c2=%4")
                    .arg(i == 1 ? QStringLiteral("p0") : QStringLiteral("j%1").arg(i - 1)).arg(i).arg(seconds(pieces[i].overlap), curve);
        if (i + 1 < count)
            text += QStringLiteral("[j%1]").arg(i);
    }
    const double total = lengthOf(pieces);
    const double in = fadeIn > 0 ? std::min(fadeIn, total) : pieces.first().from > 0 ? kClick : 0;
    const double out = fadeOut > 0 ? std::min(fadeOut, total) : pieces.last().to < length - 0.001 ? kClick : 0;
    if (in > 0)
        text += QStringLiteral(",afade=t=in:d=%1").arg(seconds(in));
    if (out > 0)
        text += QStringLiteral(",afade=t=out:st=%1:d=%2").arg(seconds(total - out), seconds(out));
    if (!tail.isEmpty())
        text += QLatin1Char(',') + tail;
    return text + QStringLiteral("[out]");
}

} // namespace SongCut
