#pragma once

#include <QList>
#include <QString>

// プレイリストのファイル（M3U / M3U8）の読み書き
namespace M3u {

struct Entry {
    QString path; // 絶対パス
    QString title;
    double duration = 0; // 秒。分からなければ 0
    // 1 つのファイルの一部だけを 1 曲にする時の範囲（秒）。end が 0 なら最後まで。
    // VLC と同じ注釈の行で書くので、知らないアプリでも曲の並びは読める
    double start = 0;
    double end = 0;
    // 範囲の曲だけが使う。ファイルの中の情報は、アルバム全体のものなので
    QString artist;
    QString album;
    int track = 0;
    bool part() const { return start > 0 || end > 0; }
    // 同じファイルの中の曲を見分ける名前。全体なら空
    QString range() const
    {
        return part() ? QStringLiteral("\n%1-%2").arg(start, 0, 'f', 3).arg(end, 0, 'f', 3) : QString();
    }
    QString key() const { return path + range(); }
    bool operator==(const Entry &) const = default;
};

// directory はプレイリストのある場所。相対パスはそこから数える。
// ネットワークの行（http など）は読み飛ばし、数を skipped に入れる
QList<Entry> parse(const QString &text, const QString &directory, int *skipped = nullptr);

// directory の中にある曲は相対パスで書く。フォルダごと動かしても使えるように
QString write(const QList<Entry> &entries, const QString &directory);

} // namespace M3u
