#include "SectionSearch.h"

#include <QRegularExpression>

#include <algorithm>

namespace {

struct Span {
    double from = 0;
    double to = 0;
};

struct Candidate {
    double at = 0;
    int strength = 0;
    double length = 0; // 同じ強さなら、長く続いた方
};

constexpr double kMargin = 0.3; // 音と絵のずれを、このくらいまで重なったとみなす

} // namespace

QStringList SectionSearch::arguments(const QString &path)
{
    // 小さくしてから調べる。細かい絵は要らず、ずっと速い
    return {QStringLiteral("-hide_banner"), QStringLiteral("-nostats"), QStringLiteral("-nostdin"),
            QStringLiteral("-progress"), QStringLiteral("pipe:1"),
            QStringLiteral("-i"), QStringLiteral("file:") + path,
            QStringLiteral("-map"), QStringLiteral("0:v:0?"), QStringLiteral("-map"), QStringLiteral("0:a:0?"),
            QStringLiteral("-vf"), QStringLiteral("scale=160:-2,blackdetect=d=0.2:pix_th=0.1,scdet=t=10"),
            QStringLiteral("-af"), QStringLiteral("silencedetect=n=-45dB:d=0.3"),
            QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-")};
}

double SectionSearch::progress(const QByteArray &output)
{
    const qsizetype at = output.lastIndexOf("out_time_us=");
    const qsizetype end = at < 0 ? -1 : output.indexOf('\n', at);
    if (end < 0)
        return -1;
    bool ok = false;
    const double us = output.sliced(at + 12, end - at - 12).trimmed().toDouble(&ok);
    return ok ? us / 1e6 : -1;
}

QList<Section> SectionSearch::parse(const QByteArray &log, double duration, bool sound)
{
    QList<Span> blacks, silences;
    QList<double> cuts;
    static const QRegularExpression pattern(QStringLiteral(
        "black_start:\\s*(-?[\\d.]+) black_end:\\s*(-?[\\d.]+)|silence_start: (-?[\\d.]+)|silence_end: (-?[\\d.]+)"
        "|lavfi\\.scd\\.time: (-?[\\d.]+)"));
    for (auto it = pattern.globalMatch(QString::fromUtf8(log)); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        if (m.hasCaptured(1))
            blacks << Span{m.captured(1).toDouble(), m.captured(2).toDouble()};
        else if (m.hasCaptured(3))
            silences << Span{m.captured(3).toDouble(), duration}; // 終わりが来なければ、最後まで無音
        else if (m.hasCaptured(4) && !silences.isEmpty())
            silences.last().to = m.captured(4).toDouble();
        else if (m.hasCaptured(5))
            cuts << m.captured(5).toDouble();
    }

    const auto quiet = [&](const Span &span) {
        return std::any_of(silences.cbegin(), silences.cend(), [&](const Span &s) {
            return s.from <= span.to + kMargin && s.to >= span.from - kMargin;
        });
    };
    QList<Candidate> all;
    for (const Span &black : std::as_const(blacks)) {
        // 音が鳴ったままの暗転は、場面の途中の演出かもしれないので選ばない
        if (!sound || quiet(black))
            all << Candidate{black.to, 3, black.to - black.from}; // 次の場面が見え始める所
    }
    for (const Span &silence : std::as_const(silences)) {
        for (auto cut = cuts.crbegin(); cut != cuts.crend(); ++cut) {
            if (*cut < silence.from - kMargin || *cut > silence.to + kMargin)
                continue;
            const double length = silence.to - silence.from;
            all << Candidate{*cut, length >= 1 ? 2 : 1, length};
            break;
        }
    }

    // 確かなものから取り、近すぎるものは捨てる。長い動画ほど間をあける（10 秒〜2 分）
    std::stable_sort(all.begin(), all.end(), [](const Candidate &a, const Candidate &b) {
        return a.strength != b.strength ? a.strength > b.strength : a.length > b.length;
    });
    const double gap = std::clamp(duration / 30, 10.0, 120.0);
    QList<Section> found{{0, {}}};
    for (const Candidate &candidate : std::as_const(all)) {
        const bool crowded = candidate.at > duration - gap / 2
            || std::any_of(found.cbegin(), found.cend(),
                           [&](const Section &s) { return std::abs(s.start - candidate.at) < gap; });
        if (!crowded)
            found << Section{candidate.at, {}};
    }
    return Sections::tidy(found);
}
