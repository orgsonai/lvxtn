#pragma once

#include <QStringList>

// 動画の AI での高画質化に、どのシェーダーを使うか。
// level は 0 が一番きれいで、機械が間に合わないたびに 1 つ上げる
namespace UpscalePlan {

constexpr int levels = 2; // これ以上は軽くできない。輪郭を整えるだけにする

// kind は film（実写）か anime。使うものが無ければ空
QStringList shaders(const QString &kind, int level);

// seconds 秒の間に dropped コマ落ちた。見て分かるほど間に合っていないか
bool tooSlow(qint64 dropped, double fps, double speed, double seconds);

} // namespace UpscalePlan
