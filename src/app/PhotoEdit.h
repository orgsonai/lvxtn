#pragma once

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QVariantMap>

// 画像の編集の記録。元の画像は変えず、これを順に当てて出来上がりを描く。
// 順番: 90 度の回転 → 反転 → 傾き直し → 色 → ぼかしや文字 → 切り抜き → 大きさ。
// 位置はどれも、傾きまで直した絵の左上を (0, 0)、右下を (1, 1) とする
struct PhotoEdit {
    struct Mark {
        enum Kind { Line, Arrow, Text, Blur, Mosaic };
        Kind kind = Line;
        QPointF a; // 線の始まり。文字は真ん中
        QPointF b;
        QColor color = Qt::red;
        double size = 0.006; // 線の太さ・文字の高さ・ぼかしの粗さ。長い辺を 1 とする
        QString text;
        bool operator==(const Mark &) const = default;
        bool area() const { return kind == Blur || kind == Mosaic; }
    };

    int turns = 0; // 右回りの回数（0〜3）
    bool flipH = false;
    bool flipV = false;
    double tilt = 0; // -45〜45 度
    QVariantMap color; // ColorState::values
    QList<Mark> marks;
    QRectF crop{0, 0, 1, 1};
    int longSide = 0; // 出来上がりの長い辺。0 なら切り抜いたまま
    bool operator==(const PhotoEdit &) const = default;

    // 見えている向きで回す・反転する。切り抜きと、置いたものも一緒に動く
    void turn(int right); // 右に 1、左に -1
    void flip(bool horizontal);

    bool empty() const { return *this == PhotoEdit(); }
    bool onlyTurned() const; // 回転と反転だけ。JPEG なら画質を落とさずに書ける

    QSize frame(QSize source) const;  // 切り抜く前の大きさ
    QSize output(QSize source) const; // 出来上がりの大きさ

    QImage base(const QImage &source) const;   // 色まで
    void draw(QImage &frame) const;            // ぼかしや文字
    QImage render(const QImage &source) const; // 全部

    // 置いたものを囲む四角（0〜1）。文字は書体で決まるので、絵の大きさが要る
    static QRectF bounds(const Mark &mark, QSizeF frame);
    int markAt(QPointF point, QSizeF frame, double reach) const; // 無ければ -1。上に描いたものが先

    QJsonObject toJson() const;
    static PhotoEdit fromJson(const QJsonObject &json);

    // 切り抜きの枠を引っ張る
    enum Handle { Inside = 0, Left = 1, Right = 2, Top = 4, Bottom = 8, New = 16 };
    static int handleAt(const QRectF &crop, QPointF point, QSizeF reach);
    // ratio は幅 ÷ 高さ（0〜1 の座標で）。0 なら自由
    static QRectF dragCrop(const QRectF &start, int handle, QPointF from, QPointF to, double ratio);
    static QRectF fitRatio(const QRectF &crop, double ratio); // 今の枠の中心で、比率に合わせる
};
