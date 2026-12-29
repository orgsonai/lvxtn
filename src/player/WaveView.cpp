#include "WaveView.h"

#include <QPainter>

#include <algorithm>

WaveView::WaveView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &WaveView::looked, this, [this] { update(); });
}

void WaveView::setEditor(SongEditor *editor)
{
    if (editor == m_editor)
        return;
    if (m_editor)
        disconnect(m_editor, nullptr, this, nullptr);
    m_editor = editor;
    if (editor)
        connect(editor, &SongEditor::changed, this, [this] { update(); });
    emit looked();
}

void WaveView::paint(QPainter *painter)
{
    if (!m_editor || !m_editor->ready() || m_to <= m_from || width() < 1)
        return;
    const QVariantList cuts = m_editor->cuts();
    const double step = (m_to - m_from) / width();
    const double middle = height() / 2;
    qsizetype cut = 0;
    for (int x = 0; x < int(width()); ++x) {
        const double at = m_from + x * step;
        while (cut < cuts.size() && cuts[cut].toMap().value(QStringLiteral("to")).toDouble() <= at)
            ++cut;
        const bool gone = cut < cuts.size() && cuts[cut].toMap().value(QStringLiteral("from")).toDouble() <= at;
        // 1 つ先の点までつなげて、拡大した時に線が切れないようにする
        const auto [low, high] = m_editor->span(at, at + step + (step < 0.0005 ? 1.0 / 8000 : 0));
        const double top = middle - high * middle;
        const double bottom = std::max(top + 1, middle - low * middle);
        painter->fillRect(QRectF(x, top, 1, bottom - top), gone ? m_faint : m_ink);
    }
}
