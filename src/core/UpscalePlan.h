#pragma once

#include <QStringList>

// 動画の AI での高画質化に、どのシェーダーを使うか。
// level は 0 が一番きれいで、機械が間に合わないたびに 1 つ上げる
namespace UpscalePlan {

constexpr int levels = 2; // これ以上は軽くできない。輪郭を整えるだけにする

// kind は film（実写）か anime。使うものが無ければ空
QStringList shaders(const QString &kind, int level);

// ffmpeg も libmpv も、シェーダーをファイルからしか読まない。アプリの中のものを一時置き場へ出して、その場所を返す。
// 出せなければ空
QString file(const QString &name);
// kind に使うもの（一番きれいな段）を、順番どおり 1 つのファイルにまとめたもの。ffmpeg は 1 つしか受け取れないため
QString bundle(const QString &kind);

// seconds 秒の間に dropped コマ落ちた。見て分かるほど間に合っていないか
bool tooSlow(qint64 dropped, double fps, double speed, double seconds);

} // namespace UpscalePlan
