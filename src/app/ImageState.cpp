#include "ImageState.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double edge = 48;     // 画面の外へ見失わないように、これだけは残す
constexpr double smallest = 32; // 絵の長い方が、これより小さくならない（画面の px）
constexpr double largest = 32;  // 等倍の何倍まで
} // namespace

ImageState::ImageState(QObject *parent)
    : QObject(parent)
{
}

double ImageState::fitScale() const
{
    if (m_view.isEmpty() || m_content.isEmpty())
        return 0;
    const QSizeF shown = m_transform.rotation % 180 ? m_content.transposed() : m_content;
    return std::min(m_view.width() / shown.width(), m_view.height() / shown.height());
}

void ImageState::setView(QSizeF view)
{
    if (view == m_view)
        return;
    m_view = view;
    apply(m_transform);
}

void ImageState::setContent(QSizeF content)
{
    if (content == m_content)
        return;
    m_content = content;
    apply(m_transform);
}

void ImageState::setPixelRatio(double ratio)
{
    if (ratio <= 0 || ratio == m_ratio)
        return;
    m_ratio = ratio;
    emit changed();
}

QSizeF ImageState::size() const
{
    return m_content * (fitScale() * m_transform.zoom);
}

QPointF ImageState::centre() const
{
    return QPointF(m_view.width() / 2, m_view.height() / 2) + m_transform.pan;
}

QPointF ImageState::panPart() const
{
    const QSizeF shown = m_transform.rotation % 180 ? size().transposed() : size();
    if (shown.isEmpty())
        return {};
    return {m_transform.pan.x() / shown.width(), m_transform.pan.y() / shown.height()};
}

QPointF ImageState::source(QPointF point) const
{
    return m_transform.toSource(point, m_view, m_content).value_or(QPointF(-1, -1));
}

double ImageState::percent() const
{
    return fitScale() * m_transform.zoom * m_ratio * 100;
}

void ImageState::apply(ViewTransform next)
{
    if (std::abs(next.zoom - 1) < 1e-6)
        next.zoom = 1; // 拡大と縮小をくり返した時の、計算の端数
    if (next.zoom <= 1)
        next.pan = {}; // 全部見えているので、ずらす意味が無い
    m_transform = next;
    if (const double fit = fitScale(); fit > 0) {
        const QSizeF shown = next.rotation % 180 ? m_content.transposed() : m_content;
        const auto clamp = [](double pan, double view, double size) {
            const double limit = (view + size) / 2 - std::min({edge, size, view});
            return std::clamp(pan, -limit, limit);
        };
        const double scale = fit * next.zoom;
        m_transform.pan = {clamp(next.pan.x(), m_view.width(), shown.width() * scale),
                           clamp(next.pan.y(), m_view.height(), shown.height() * scale)};
    }
    emit changed();
}

void ImageState::zoomBy(double factor, QPointF point)
{
    const double fit = fitScale();
    if (fit <= 0 || factor <= 0)
        return;
    // 窓に合わせた大きさは、制限の外でも必ず選べる
    const double low = std::min(1.0, smallest / (fit * std::max(m_content.width(), m_content.height())));
    const double high = std::max(1.0, largest / (fit * m_ratio));
    const double zoom = std::clamp(m_transform.zoom * factor, low, high);
    if (zoom != m_transform.zoom)
        apply(m_transform.zoomedAt(point, m_view, zoom));
}

void ImageState::fit()
{
    ViewTransform next = m_transform;
    next.zoom = 1;
    next.pan = {};
    apply(next);
}

void ImageState::actual(QPointF point)
{
    if (const double fit = fitScale(); fit > 0)
        apply(m_transform.zoomedAt(point, m_view, 1 / (fit * m_ratio)));
}

void ImageState::panBy(QPointF distance)
{
    if (m_transform.zoom <= 1)
        return;
    ViewTransform next = m_transform;
    next.pan += distance;
    apply(next);
}

void ImageState::recentre()
{
    ViewTransform next = m_transform;
    next.pan = {};
    apply(next);
}

void ImageState::rotate(int degrees)
{
    ViewTransform next = m_transform;
    next.rotation = ((next.rotation + degrees) % 360 + 360) % 360;
    // 向きが変わると窓への収まり方も変わる。合わせ直す
    next.zoom = 1;
    next.pan = {};
    apply(next);
}

void ImageState::flip(bool horizontal)
{
    ViewTransform next = m_transform;
    // 反転は回転より先にかかる。横倒しの時は、元の絵では逆の軸になる
    if (horizontal == (next.rotation % 180 == 0))
        next.flipH = !next.flipH;
    else
        next.flipV = !next.flipV;
    apply(next);
}

void ImageState::reset()
{
    apply({});
}
