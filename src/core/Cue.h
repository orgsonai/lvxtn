#pragma once

#include "M3u.h"

// CUE シート。1 つの長いファイルを、曲ごとの範囲に分ける
namespace Cue {
// file は CUE シート自身の場所。中に書かれた曲のファイルは、そこから探す。
// 「.wav」と書いてあって実物が「.flac」のことも多いので、同じ名前の別の形式も探す
QList<M3u::Entry> parse(const QString &text, const QString &file);
}
