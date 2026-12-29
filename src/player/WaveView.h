#pragma once

#include "SongEditor.h"

#include <QColor>
#include <QQuickPaintedItem>

// 曲の波形。消す所は薄く描く
class WaveView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SongEditor *editor MEMBER m_editor WRITE setEditor NOTIFY looked)
    Q_PROPERTY(double from MEMBER m_from NOTIFY looked) // 見えている範囲。元の曲の秒
    Q_PROPERTY(double to MEMBER m_to NOTIFY looked)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY looked)
    Q_PROPERTY(QColor faint MEMBER m_faint NOTIFY looked)

public:
    explicit WaveView(QQuickItem *parent = nullptr);
    void setEditor(SongEditor *editor);
    void paint(QPainter *painter) override;

signals:
    void looked();

private:
    SongEditor *m_editor = nullptr;
    double m_from = 0;
    double m_to = 0;
    QColor m_ink;
    QColor m_faint;
};
