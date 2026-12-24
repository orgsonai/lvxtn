#pragma once

#include <QList>

// 画像の高画質化を、どの順で作り、何を捨てるか。
// 今の画像 → めくる向きの先 → 後ろ、の順に並べ、枚数とメモリの先に届いた方で止める
namespace ReadAhead {

enum class Scope { Range, Memory, Both };

struct Settings {
    Scope scope = Scope::Both;
    int ahead = 5;
    int behind = 2;
    qint64 memory = 0; // バイト。Range の時は使わない
};

struct Plan {
    QList<int> wanted; // 作る・残す順。先頭が一番大事
    QList<int> evict;  // 今メモリにあって、もう要らないもの
};

// sizes は全部の画像の、作った後の大きさ（バイト）。0 は作る必要のないもの
Plan plan(int current, int direction, const QList<qint64> &sizes, const QList<int> &inMemory,
          const Settings &settings);

} // namespace ReadAhead
