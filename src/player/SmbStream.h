#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

struct mpv_handle;

// NAS（smb）の動画と曲を、直接読む。デスクトップの接続（kio-fuse など）越しでは、途中へ飛んだ時や
// ほかの読み手がいる時に遅くなり、先の分を確保し続けられないため。
// 直接読めない時は、つないであるフォルダの側から読む
namespace SmbStream {
bool usable();                              // libsmbclient と一緒に組み立ててある
void attach(mpv_handle *handle);            // 読み手として登録する
bool handles(const QString &local);         // つないである NAS の中の、smb のもの
QByteArray target(const QString &local);    // libmpv に渡す名前
QString local(const QString &target);       // 元に戻す。当てはまらなければ、そのまま

// アプリを閉じるまでだけ覚える。ファイルには書かない
void learn(const QString &host, const QString &user, const QString &password);
void learnFrom(const QString &address);     // smb://名前:パスワード@nas/… から
// パスワードが要ると分かった時に呼ぶ。読み手のスレッドから呼ばれるので、中では画面の側へ回すだけにする
void onDenied(const std::function<void(const QString &host, const QString &user)> &tell);
}
