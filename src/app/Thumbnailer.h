#pragma once

#include <QImage>
#include <QString>

#include <atomic>

// 動画の小さな絵。freedesktop 共通の置き場（~/.cache/thumbnails）を使い、ファイラーと共有する。
// 時間がかかるので、画面とは別のスレッドで呼ぶ
namespace Thumbnailer {
QString cacheFile(const QString &path); // 長い辺 256 の絵の置き場所
// Here = この PC の中。Away = ネットワーク上。再生が読み込みを待っている間は休み、時間も長めに待つ。
// Kept = 前に作ったものがあれば出すだけ
enum class From { Here, Away, Kept };
QImage video(const QString &path, const std::atomic_bool &cancelled, From from = From::Here);
void hold(int change); // 読み込みを待っている再生の数を増減する。0 になるまで、Away は次を作らない
void quit(); // 終わる時。待つのをやめる
// 途中だけを読める場所か。読めない所では、1 枚のために動画を丸ごと取り寄せることになる
bool partly(const QString &path);
// at 秒の所の絵。その場で見るだけなので、置き場には残さない
QImage frame(const QString &path, double at, const std::atomic_bool &cancelled);
}
