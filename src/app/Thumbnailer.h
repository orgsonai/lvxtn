#pragma once

#include <QImage>
#include <QString>

#include <atomic>

// 動画の小さな絵。freedesktop 共通の置き場（~/.cache/thumbnails）を使い、ファイラーと共有する。
// 時間がかかるので、画面とは別のスレッドで呼ぶ
namespace Thumbnailer {
QString cacheFile(const QString &path); // 長い辺 256 の絵の置き場所
// ネットワーク上のものは、再生に使う通信を減らさないよう、作らない（作ってあれば出す）。最初は偽
void setAway(bool on);
QImage video(const QString &path, const std::atomic_bool &cancelled);
// at 秒の所の絵。その場で見るだけなので、置き場には残さない
QImage frame(const QString &path, double at, const std::atomic_bool &cancelled);
}
