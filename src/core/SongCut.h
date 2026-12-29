#pragma once

#include <QList>
#include <QString>

// 曲の切り貼りの計算。どこを残すか、つなぎ目をどこに置けば波形が合うか、ffmpeg にどう頼むか。
// 時刻はすべて元の曲の秒
namespace SongCut {

struct Range {
    double from = 0;
    double to = 0;
    bool operator==(const Range &) const = default;
};

// 消す範囲を足す・戻す。重なったものと、間がほとんど無いものはまとめる
QList<Range> add(QList<Range> cuts, Range cut, double length);
QList<Range> giveBack(const QList<Range> &cuts, Range range, double length);

// 調べるための、1 本にまとめた音
struct Sound {
    const qint16 *data = nullptr;
    qsizetype count = 0;
    int rate = 1;
};

struct Seam {
    double left = 0;    // ここまで鳴らして
    double right = 0;   // ここへ続ける
    double shift = 0;   // 頼まれた所から right を動かした量
    double match = 0;   // 波形の合い具合。1 なら同じ形、0 なら無関係
    double overlap = 0; // 重ねる長さ
};

// cut を消した時のつなぎ目。align なら、right を前後 0.25 秒で動かし、left の周りと波形が一番合う所にする。
// right は limit を越えない（次に消す所の手前）
Seam join(const Sound &sound, Range cut, double limit, bool align);

struct Piece {
    double from = 0;
    double to = 0;
    double overlap = 0; // 前の部分と重ねる長さ
    double match = 0;
};

// 残す部分を順に。cuts は add で作ったもの
QList<Piece> pieces(const QList<Range> &cuts, const QList<Seam> &seams, double length);
double lengthOf(const QList<Piece> &pieces);
double toResult(const QList<Piece> &pieces, double original); // 消した所なら、そのつなぎ目
double toOriginal(const QList<Piece> &pieces, double result);

// 残す部分をつなぐ filter_complex。入り口は [0:a:0]、出口は [out]。tail は最後に足す部品
QString graph(const QList<Piece> &pieces, double length, double fadeIn, double fadeOut, const QString &tail = {});

} // namespace SongCut
