#pragma once

#include <QString>
#include <QStringList>

enum class MediaKind { Other, Folder, Book, Image, Video, Audio, Playlist, Disc };

namespace Media {

// 名前だけで決める。一覧に並べる時に使う（中身は開く時に確かめる）
MediaKind kindOfName(const QString &fileName);
// 実物を見る。DVD のフォルダとドライブもここで分かる
MediaKind kindOfPath(const QString &path);
// 画面側で使う名前: "image" など
QString kindName(MediaKind kind);

// 動画に足せる字幕か
bool isSubtitle(const QString &fileName);

bool isBlockDevice(const QString &path);
bool isDvdFolder(const QString &path);

// 2.jpg が 10.jpg より前に来る並べ方
bool naturalLess(const QString &a, const QString &b);

// フォルダなら中の音楽を（奥まで）名前順に、ファイルならそのまま返す
QStringList collectAudio(const QStringList &paths, bool videos = false);

} // namespace Media
