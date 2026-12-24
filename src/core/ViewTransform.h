#pragma once

#include <QPointF>
#include <QSizeF>

#include <optional>

// 動画と画像の見せ方。元の絵に「反転 → 回転 → 窓に収める・拡大 → 移動」の順でかける。
struct ViewTransform {
    double zoom = 1.0;
    QPointF pan;      // 真ん中からのずれ（画面の px）
    int rotation = 0; // 右回りに 0 / 90 / 180 / 270
    bool flipH = false;
    bool flipV = false;

    // 元の絵の位置（0〜1）が、画面のどこに出るか
    QPointF toView(QPointF source, QSizeF view, QSizeF content) const;
    // 画面の位置が、元の絵のどこか（0〜1）。絵の外なら空。DVD メニューのクリックに使う
    std::optional<QPointF> toSource(QPointF view, QSizeF viewSize, QSizeF content) const;
    // 指した所を動かさずに拡大する
    ViewTransform zoomedAt(QPointF point, QSizeF view, double newZoom) const;

private:
    double scale(QSizeF view, QSizeF content) const;
};
