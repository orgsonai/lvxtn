#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// 何曲かを並べて 1 つにする計算。どこで鳴るか、動かした時にどう並ぶか、ffmpeg にどう頼むか
namespace SongJoin {

constexpr int kLanes = 4;
constexpr double kDeepest = 30;   // 重ねられる長さ
constexpr double kWidest = 3600;  // 空けられる長さ

// 並べた曲 1 つ。QList の中の順が、同じ段の中の順
struct Clip {
    int id = 0;
    int song = 0; // songs の何番目か
    int lane = 0;
    double gap = 0;  // 同じ段の前の曲との間。負なら重ねる。段の先頭なら、始まるまでの秒
    double from = 0; // 曲の中の、使う所
    double to = 0;
    double gain = 0; // dB
    double fadeIn = 0;
    double fadeOut = 0;
    double length() const { return to - from; }
    bool operator==(const Clip &) const = default;
};

struct Place {
    double at = 0;
    double end = 0;
    double in = 0;  // 前の曲と重ねる長さ
    double out = 0; // 次の曲と重ねる長さ
};

// 間を、できる範囲に収める
QList<Clip> settled(QList<Clip> clips);
QList<Place> places(const QList<Clip> &clips); // clips と同じ並び。clips は settled のもの
double lengthOf(const QList<Clip> &clips);

// 同じ段の中で、前か後ろの曲と入れ替える。間は、その場所のものを使う
QList<Clip> swapped(QList<Clip> clips, int id, int by);

struct Moved {
    QList<Clip> clips;
    QString what; // gap / order / lane。変わらなければ空
    double gap = 0;
};
// lane の at 秒の所へ引いて動かす。snap 秒より近ければ、前の曲にぴったり付ける
Moved moved(const QList<Clip> &clips, int id, int lane, double at, double snap = 0);

struct Song {
    QString path;
    double start = 0; // ファイルの中の始まり（CUE シートの曲）
    double length = 0;
    bool mono = false;
};

struct Render {
    QStringList inputs;
    QString graph; // 出口は [out]
};
// from から to までを作る。to が 0 なら最後まで。guard なら −1 dB を超える瞬間を抑える
Render render(const QList<Clip> &clips, const QList<Song> &songs, int rate, bool mono, bool guard, double from = 0, double to = 0);
bool overlaps(const QList<Clip> &clips); // 同時に鳴る所がある

} // namespace SongJoin
