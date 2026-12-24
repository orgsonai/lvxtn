#include "PhotoCanvas.h"

#include <QPainter>

#include <algorithm>
#include <cmath>

PhotoCanvas::PhotoCanvas(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &PhotoCanvas::comparingChanged, this, [this] { update(); });
    connect(this, &PhotoCanvas::groundChanged, this, [this] { update(); });
}

void PhotoCanvas::setEditor(PhotoEditor *editor)
{
    if (m_editor == editor)
        return;
    if (m_editor)
        disconnect(m_editor, nullptr, this, nullptr);
    m_editor = editor;
    if (m_editor) {
        connect(m_editor, &PhotoEditor::changed, this, [this] { update(); });
        connect(m_editor, &PhotoEditor::toolChanged, this, [this] {
            fit(); // 出す範囲が変わるので
        });
    }
    fit();
    emit editorChanged();
}

QRectF PhotoCanvas::part() const
{
    if (!m_editor || (m_editor->tool() == QLatin1String("crop") && !m_comparing))
        return QRectF(0, 0, 1, 1);
    return m_editor->edit().crop;
}

QRectF PhotoCanvas::place() const
{
    const QSizeF image = m_editor ? QSizeF(m_editor->preview().size()) : QSizeF();
    if (image.isEmpty())
        return {};
    const QRectF visible = part();
    const double margin = std::min({24.0, width() / 8, height() / 8}); // 枠の角をつかめるように空ける
    const QSizeF size = QSizeF(visible.width() * image.width(), visible.height() * image.height())
                            .scaled(QSizeF(width() - 2 * margin, height() - 2 * margin), Qt::KeepAspectRatio) * m_zoom;
    return QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2) + m_pan, size);
}

QSizeF PhotoCanvas::shown() const
{
    const QRectF visible = part(), at = place();
    return {at.width() / visible.width(), at.height() / visible.height()};
}

QPointF PhotoCanvas::toPicture(QPointF at) const
{
    const QRectF visible = part(), to = place();
    if (to.isEmpty())
        return {};
    return {visible.x() + (at.x() - to.x()) / to.width() * visible.width(),
            visible.y() + (at.y() - to.y()) / to.height() * visible.height()};
}

QPointF PhotoCanvas::toScreen(QPointF point) const
{
    const QRectF visible = part(), to = place();
    return {to.x() + (point.x() - visible.x()) / visible.width() * to.width(),
            to.y() + (point.y() - visible.y()) / visible.height() * to.height()};
}

void PhotoCanvas::press(QPointF at)
{
    if (m_editor)
        m_editor->press(toPicture(at), shown());
}

void PhotoCanvas::drag(QPointF at)
{
    if (m_editor)
        m_editor->drag(toPicture(at));
}

void PhotoCanvas::release()
{
    if (m_editor)
        m_editor->release();
}

int PhotoCanvas::cursorAt(QPointF at) const
{
    return m_editor ? int(m_editor->cursorAt(toPicture(at), shown())) : int(Qt::ArrowCursor);
}

void PhotoCanvas::zoomBy(double factor, QPointF at)
{
    const double next = std::clamp(m_zoom * factor, 1.0, 32.0);
    if (next == 1) {
        fit();
        return;
    }
    // 指した所が動かないように
    const QPointF middle = QPointF(width(), height()) / 2;
    m_pan = at - middle - (at - middle - m_pan) * (next / m_zoom);
    m_zoom = next;
    panBy({});
}

void PhotoCanvas::panBy(QPointF distance)
{
    m_pan += distance;
    // 端は必ず残す
    const QSizeF size = place().size();
    const double x = std::max(0.0, (size.width() - width()) / 2 + 40), y = std::max(0.0, (size.height() - height()) / 2 + 40);
    m_pan = {std::clamp(m_pan.x(), -x, x), std::clamp(m_pan.y(), -y, y)};
    update();
}

void PhotoCanvas::fit()
{
    m_zoom = 1;
    m_pan = {};
    update();
}

void PhotoCanvas::paint(QPainter *painter)
{
    if (!m_editor || !m_editor->ready())
        return;
    const QImage image = m_editor->preview();
    const QRectF visible = part(), to = place();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, to.width() < visible.width() * image.width() * 4);
    painter->drawImage(to, image, QRectF(visible.x() * image.width(), visible.y() * image.height(),
                                         visible.width() * image.width(), visible.height() * image.height()));
    if (m_comparing)
        return;

    const auto outline = [&](const QRectF &rect) {
        // 明るい絵でも暗い絵でも見えるように、黒と白を並べる
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(0, 0, 0, 160), 1));
        painter->drawRect(rect.adjusted(-1, -1, 1, 1));
        painter->setPen(QPen(Qt::white, 1));
        painter->drawRect(rect);
    };
    if (m_editor->tool() == QLatin1String("crop")) {
        const QRectF crop = m_editor->edit().crop;
        const QRectF frame = QRectF(toScreen(crop.topLeft()), toScreen(crop.bottomRight())).toAlignedRect();
        QColor shade = m_ground;
        shade.setAlphaF(0.65f);
        painter->setClipRegion(QRegion(to.toAlignedRect()) - QRegion(frame.toRect()));
        painter->fillRect(to.toAlignedRect(), shade);
        painter->setClipping(false);
        painter->setPen(QPen(QColor(255, 255, 255, 90), 1)); // 3 つに分ける線
        for (int i = 1; i < 3; ++i) {
            const double x = std::round(frame.x() + frame.width() * i / 3), y = std::round(frame.y() + frame.height() * i / 3);
            painter->drawLine(QPointF(x, frame.top()), QPointF(x, frame.bottom()));
            painter->drawLine(QPointF(frame.left(), y), QPointF(frame.right(), y));
        }
        outline(frame);
        painter->setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::FlatCap));
        const double arm = std::min({18.0, frame.width() / 3, frame.height() / 3});
        for (const double sx : {0.0, 1.0}) {
            for (const double sy : {0.0, 1.0}) {
                const QPointF corner(frame.x() + sx * frame.width(), frame.y() + sy * frame.height());
                painter->drawLine(corner, corner + QPointF(sx ? -arm : arm, 0));
                painter->drawLine(corner, corner + QPointF(0, sy ? -arm : arm));
            }
        }
    } else if (m_editor->picked()) {
        const QRectF box = m_editor->pickedBounds();
        outline(QRectF(toScreen(box.topLeft()), toScreen(box.bottomRight())).adjusted(-4, -4, 4, 4));
    }
}
