#pragma once

#include <QImage>
#include <QString>

// モニターのクセに合わせて色を直すためのファイル（.icc / .icm）。
// 画面に出す直前に、標準の色（sRGB）→ そのモニターの色 の表を通す
namespace ScreenProfile {

constexpr int side = 33; // 表の 1 辺

// 使えなければ理由。使えれば空
QString problem(const QString &path);
// シェーダーへ渡す絵。並びは CubeLut::strip と同じ。使えなければ空
QImage strip(const QString &path);

} // namespace ScreenProfile
