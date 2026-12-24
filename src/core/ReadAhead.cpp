#include "ReadAhead.h"

#include <algorithm>
#include <utility>

namespace ReadAhead {

Plan plan(int current, int direction, const QList<qint64> &sizes, const QList<int> &inMemory,
          const Settings &settings)
{
    Plan result;
    const int count = int(sizes.size());
    if (current >= 0 && current < count) {
        const int step = direction < 0 ? -1 : 1;
        const bool unlimited = settings.scope == Scope::Memory;
        const int ahead = unlimited ? count : std::max(0, settings.ahead);
        const int behind = unlimited ? count : std::max(0, settings.behind);

        QList<int> order{current};
        if (unlimited) {
            // 量だけで決める時も、先の方を多く持つ（先 2 枚につき後ろ 1 枚）
            for (int back = 1, front = 1; back < count || front < count; ++back, front += 2)
                order << current + step * front << current + step * (front + 1) << current - step * back;
        } else {
            for (int i = 1; i <= ahead; ++i)
                order << current + step * i;
            for (int i = 1; i <= behind; ++i)
                order << current - step * i;
        }

        qint64 used = 0;
        for (const int index : std::as_const(order)) {
            if (index < 0 || index >= count || sizes.at(index) <= 0)
                continue;
            // 今見ている 1 枚は、上限が小さくても必ず作る
            if (settings.scope != Scope::Range && index != current && used + sizes.at(index) > settings.memory)
                break;
            used += sizes.at(index);
            result.wanted << index;
        }
    }
    for (const int index : inMemory) {
        if (!result.wanted.contains(index))
            result.evict << index;
    }
    return result;
}

} // namespace ReadAhead
