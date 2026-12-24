#include "Sections.h"

#include <algorithm>
#include <cmath>

namespace {
// 区切りの頭へ飛んでも、絵のコマの都合で少しだけ手前になることがある
constexpr double kNear = 0.1;
constexpr double kBackToStart = 3;
constexpr double kTooClose = 0.5; // これより近い所には足さない
}

QList<Section> Sections::tidy(QList<Section> sections)
{
    sections.removeIf([](const Section &s) { return !std::isfinite(s.start) || s.start < 0; });
    std::stable_sort(sections.begin(), sections.end(),
                     [](const Section &a, const Section &b) { return a.start < b.start; });
    if (sections.size() == 1 && sections.first().start <= kNear)
        sections.clear();
    return sections;
}

int Sections::add(QList<Section> &sections, double start)
{
    if (sections.isEmpty() && start >= kTooClose)
        sections << Section{};
    const auto after = std::upper_bound(sections.begin(), sections.end(), start,
                                        [](double p, const Section &s) { return p < s.start; });
    if ((after != sections.end() && after->start - start < kTooClose)
        || (after != sections.begin() && start - std::prev(after)->start < kTooClose))
        return -1;
    const int index = int(after - sections.begin());
    sections.insert(index, Section{start, {}});
    return index;
}

int Sections::at(const QList<Section> &sections, double position)
{
    const auto after = std::upper_bound(sections.begin(), sections.end(), position + kNear,
                                        [](double p, const Section &s) { return p < s.start; });
    return int(after - sections.begin()) - 1;
}

double Sections::end(const QList<Section> &sections, int index, double duration)
{
    return index + 1 < sections.size() ? sections[index + 1].start : duration;
}

int Sections::step(const QList<Section> &sections, double position, int count)
{
    const int now = at(sections, position);
    int target = now + count;
    if (count < 0 && now >= 0 && position - sections[now].start > kBackToStart)
        ++target;
    return target >= 0 && target < sections.size() ? target : -1;
}
