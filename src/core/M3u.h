#pragma once

#include <QList>
#include <QString>

// プレイリストのファイル（M3U / M3U8）の読み書き
namespace M3u {

struct Entry {
    QString path; // 絶対パス
    QString title;
    double duration = 0; // 秒。分からなければ 0
    bool operator==(const Entry &) const = default;
};

// directory はプレイリストのある場所。相対パスはそこから数える。
// ネットワークの行（http など）は読み飛ばし、数を skipped に入れる
QList<Entry> parse(const QString &text, const QString &directory, int *skipped = nullptr);

// directory の中にある曲は相対パスで書く。フォルダごと動かしても使えるように
QString write(const QList<Entry> &entries, const QString &directory);

} // namespace M3u
