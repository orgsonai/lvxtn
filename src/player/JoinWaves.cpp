#include "JoinWaves.h"

#include <QPainter>

#include <algorithm>
#include <cmath>

JoinWaves::JoinWaves(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &JoinWaves::looked, this, [this] { update(); });
}

void JoinWaves::setJoiner(SongJoiner *joiner)
{
    if (joiner == m_joiner)
        return;
    if (m_joiner)
        disconnect(m_joiner, nullptr, this, nullptr);
    m_joiner = joiner;
    if (joiner)
        connect(joiner, &SongJoiner::changed, this, [this] { update(); });
    emit looked();
}

void JoinWaves::paint(QPainter *painter)
{
    if (!m_joiner || !m_joiner->ready() || m_to <= m_from || width() < 1)
        return;
    const QList<SongJoin::Clip> &clips = m_joiner->shape();
    const QList<SongJoin::Place> places = SongJoin::places(clips);
    const double step = (m_to - m_from) / width();
    const double half = (m_laneHeight - m_headRoom - 4) / 2;
    for (int i = 0; i < clips.size(); ++i) {
        const int first = std::max(0, int(std::ceil((places[i].at - m_from) / step)));
        const int last = std::min(int(width()), int((places[i].end - m_from) / step));
        const double middle = clips[i].lane * m_laneHeight + m_headRoom + half;
        for (int x = first; x < last; ++x) {
            const double at = m_from + x * step - places[i].at + clips[i].from;
            const auto [low, high] = m_joiner->span(i, at, at + step);
            const double top = middle - high * half;
            painter->fillRect(QRectF(x, top, 1, std::max(1.0, (high - low) * half)), m_ink);
        }
    }
}
