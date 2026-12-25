#pragma once

#include "ViewTransform.h"

#include <QObject>
#include <QPointF>
#include <QSizeF>

// 1 つのタブの、画像と動画の見せ方。計算は ViewTransform、ここは画面とのつなぎと行き過ぎの防止
class ImageState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QSizeF view READ view WRITE setView NOTIFY changed)
    Q_PROPERTY(QSizeF content READ content WRITE setContent NOTIFY changed)
    Q_PROPERTY(double pixelRatio READ pixelRatio WRITE setPixelRatio NOTIFY changed)
    // 絵を置く所。回す前の大きさと、真ん中の位置
    Q_PROPERTY(QSizeF size READ size NOTIFY changed)
    Q_PROPERTY(QPointF centre READ centre NOTIFY changed)
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)    // 窓に合わせた時が 1
    Q_PROPERTY(QPointF panPart READ panPart NOTIFY changed) // ずれ。見えている絵の幅と高さを 1 とする
    Q_PROPERTY(int rotation READ rotation NOTIFY changed)
    Q_PROPERTY(bool flipH READ flipH NOTIFY changed)
    Q_PROPERTY(bool flipV READ flipV NOTIFY changed)
    Q_PROPERTY(bool fitted READ fitted NOTIFY changed)   // 窓に合わせている
    Q_PROPERTY(bool centred READ centred NOTIFY changed) // 真ん中に出ている
    Q_PROPERTY(double percent READ percent NOTIFY changed) // 等倍が 100

public:
    explicit ImageState(QObject *parent = nullptr);

    QSizeF view() const { return m_view; }
    QSizeF content() const { return m_content; }
    double pixelRatio() const { return m_ratio; }
    void setView(QSizeF view);
    void setContent(QSizeF content);
    void setPixelRatio(double ratio);

    QSizeF size() const;
    QPointF centre() const;
    double zoom() const { return m_transform.zoom; }
    QPointF panPart() const;
    int rotation() const { return m_transform.rotation; }
    bool flipH() const { return m_transform.flipH; }
    bool flipV() const { return m_transform.flipV; }
    bool fitted() const { return m_transform.zoom == 1 && m_transform.pan.isNull(); }
    bool centred() const { return m_transform.pan.isNull(); }
    double percent() const;

    // 画面の位置が、元の絵のどこか（0〜1）。絵の外なら (-1, -1)。DVD メニューに使う
    Q_INVOKABLE QPointF source(QPointF point) const;
    // factor 倍にする。point にあるものは、その場所から動かない
    Q_INVOKABLE void zoomBy(double factor, QPointF point);
    Q_INVOKABLE void fit();
    Q_INVOKABLE void actual(QPointF point);
    Q_INVOKABLE void panBy(QPointF distance); // 窓に合わせた時より大きくしている間だけ動く
    Q_INVOKABLE void recentre();              // 大きさはそのままで、真ん中へ
    Q_INVOKABLE void rotate(int degrees);
    Q_INVOKABLE void flip(bool horizontal); // 見えている向きでの左右・上下
    Q_INVOKABLE void reset();

signals:
    void changed();

private:
    double fitScale() const;
    void apply(ViewTransform next);

    ViewTransform m_transform;
    QSizeF m_view;
    QSizeF m_content;
    double m_ratio = 1;
};
