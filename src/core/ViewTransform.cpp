#include "ViewTransform.h"

#include <algorithm>

namespace {

// 画面は下向きが正なので、この式で右回りになる
QPointF turnRight(QPointF p, int degrees)
{
    switch (((degrees % 360) + 360) % 360) {
    case 90:
        return {-p.y(), p.x()};
    case 180:
        return {-p.x(), -p.y()};
    case 270:
        return {p.y(), -p.x()};
    default:
        return p;
    }
}

QPointF centre(QSizeF s)
{
    return {s.width() / 2, s.height() / 2};
}

} // namespace

double ViewTransform::scale(QSizeF view, QSizeF content) const
{
    const QSizeF shown = rotation % 180 ? content.transposed() : content;
    return std::min(view.width() / shown.width(), view.height() / shown.height()) * zoom;
}

QPointF ViewTransform::toView(QPointF source, QSizeF view, QSizeF content) const
{
    QPointF p((source.x() - 0.5) * content.width(), (source.y() - 0.5) * content.height());
    if (flipH)
        p.setX(-p.x());
    if (flipV)
        p.setY(-p.y());
    return turnRight(p, rotation) * scale(view, content) + centre(view) + pan;
}

std::optional<QPointF> ViewTransform::toSource(QPointF point, QSizeF view, QSizeF content) const
{
    if (view.isEmpty() || content.isEmpty() || zoom <= 0)
        return std::nullopt;
    QPointF p = turnRight((point - centre(view) - pan) / scale(view, content), -rotation);
    if (flipH)
        p.setX(-p.x());
    if (flipV)
        p.setY(-p.y());
    const QPointF s(p.x() / content.width() + 0.5, p.y() / content.height() + 0.5);
    if (s.x() < 0 || s.x() > 1 || s.y() < 0 || s.y() > 1)
        return std::nullopt;
    return s;
}

ViewTransform ViewTransform::zoomedAt(QPointF point, QSizeF view, double newZoom) const
{
    ViewTransform next = *this;
    const QPointF fromCentre = point - centre(view);
    next.zoom = newZoom;
    next.pan = fromCentre - (fromCentre - pan) * (newZoom / zoom);
    return next;
}
