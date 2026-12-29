#pragma once

#include "SongJoiner.h"

#include <QColor>
#include <QQuickPaintedItem>

// つなぐ曲の波形。段ごとに 1 行。枠と名前は画面側で描く
class JoinWaves : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SongJoiner *joiner MEMBER m_joiner WRITE setJoiner NOTIFY looked)
    Q_PROPERTY(double from MEMBER m_from NOTIFY looked)
    Q_PROPERTY(double to MEMBER m_to NOTIFY looked)
    Q_PROPERTY(double laneHeight MEMBER m_laneHeight NOTIFY looked)
    Q_PROPERTY(double headRoom MEMBER m_headRoom NOTIFY looked) // 段の上の、名前の分
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY looked)

public:
    explicit JoinWaves(QQuickItem *parent = nullptr);
    void setJoiner(SongJoiner *joiner);
    void paint(QPainter *painter) override;

signals:
    void looked();

private:
    SongJoiner *m_joiner = nullptr;
    double m_from = 0;
    double m_to = 0;
    double m_laneHeight = 64;
    double m_headRoom = 20;
    QColor m_ink;
};
