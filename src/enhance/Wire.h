#pragma once

#include <cstdint>

// アプリと lvxtn-enhance のやり取り。標準入力に Ask と RGB の絵（1 点 3 バイト、すき間なし）、
// 標準出力に Answer と、ok なら大きくした絵。同じ機械の中だけなので、数の並びはそのまま送る
namespace Wire {

constexpr uint32_t magic = 0x4c565831; // LVX1
constexpr int noGpu = 3;               // 使える GPU が無い時の終了コード
constexpr int photoScale = 4;
constexpr int drawingScale = 2;

struct Ask {
    uint32_t mark = magic;
    int32_t drawing = 0; // 0 なら写真
    int32_t clean = 0;   // ざらつきを取る強さ。0〜2
    int32_t width = 0;
    int32_t height = 0;
};

struct Answer {
    uint32_t mark = magic;
    int32_t ok = 0;
    int32_t width = 0;
    int32_t height = 0;
};

} // namespace Wire
