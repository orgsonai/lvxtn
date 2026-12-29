#pragma once

#include <QList>
#include <QString>

#include <optional>

// 曲の音量を揃えるための計算。測った値から、曲ごとに何 dB 動かすかを決める。
// 再生と一括変換の両方がこの結果を使う
namespace Loudness {

struct Track {
    double lufs = 0;     // 耳で感じる大きさ（EBU R128）
    double truePeak = 0; // 一番大きい瞬間（dBTP）
    int album = -1;      // 同じ番号は 1 枚のアルバム。-1 は無し
};

struct Options {
    std::optional<double> target; // 空なら、測れた曲の平均
    double ceiling = -1.0;        // 一番大きい瞬間がこれを超えないようにする
    bool keepAlbums = false;      // アルバムの中の差を残す
};

struct Plan {
    double target = 0;   // 実際に揃える大きさ
    double lowered = 0;  // 音割れを防ぐために、全体を下げた量
    QList<double> gains; // 曲ごとに動かす量（dB）
};

// 無音などで測れなかった曲（lufs が -70 以下）は動かさず、計算にも入れない
Plan plan(const QList<Track> &tracks, const Options &options = {});

// 音量を gain だけ動かす ffmpeg の部品。動かさないなら空。
// guard なら、上げて -1 dB を超える瞬間だけを抑える（下げる時は付けない）
QString filter(double gain, bool guard);

} // namespace Loudness
