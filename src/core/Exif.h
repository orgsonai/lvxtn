#pragma once

#include <QByteArray>
#include <QSize>

// 撮影情報（Exif）の持ち運び。日時やカメラの名前を残し、位置だけを消すこともできる。
// 中の小さな見本や、メーカー独自の部分には、隠したはずの絵が残っていることがあるので必ず消す
namespace Exif {
enum class Keep { All, NoPlace, None }; // 全部残す / 位置情報だけ消す / 全部消す

// JPEG・PNG・WebP の中の撮影情報（TIFF の形）。無ければ空
QByteArray read(const QByteArray &file);
int orientation(const QByteArray &tiff); // 1〜8。無ければ 1

// 描き直した絵に付けるために整える。向きは絵の側で直してあるので 1 にする
QByteArray forNewPicture(QByteArray tiff, Keep keep, QSize size);
QByteArray insert(const QByteArray &file, const QByteArray &tiff); // JPEG と PNG。ほかはそのまま返す

// JPEG の絵に触らずに向きだけ変える。画質は落ちない。JPEG でなければ空。
// turns は右回りの回数。回した後に反転する
QByteArray turnJpeg(const QByteArray &file, int turns, bool flipH, bool flipV, Keep keep);
}
