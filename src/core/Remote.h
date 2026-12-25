#pragma once

#include <QString>
#include <QStringList>

#include <utility>

// NAS やネット上の場所の見分け方と、書き方のそろえ方。ここではつながない
namespace Remote {

// 「smb://…」「https://…」のような、つなぐ前の場所
bool isAddress(const QString &path);
// 再生の部品が、そのままつないで読めるもの（http・https）
bool direct(const QString &path);
// フォルダのように見えるよう、先につなぐもの（smb・sftp など）
bool mountable(const QString &path);
// 通信をはさんで読むもの。つないである NAS のフォルダの中も
bool away(const QString &path);
// あるはずのもの。つなぐ前の場所は、開くまで分からないので、ある方に入れる
bool there(const QString &path);

// 手で書いた場所を直す。「\\nas\映画」「nas/映画」は smb にする。開けない書き方なら空
QString tidy(const QString &written);
// 見せる名前。最後の 1 つ分
QString name(const QString &path);
// つないだ先の置き場は、つなぐたびに変わる。覚えておく時は、元の書き方に戻す。パスワードは外す
QString steady(const QString &path);
QString withoutPassword(const QString &address);

// url をつないだら local になった時の、頭どうしの組。同じ NAS のほかのファイルにも使える
std::pair<QString, QString> bases(const QString &url, const QString &local);
// 組を使って書き替えた場所。当てはまらなければ空
QString moved(const QString &url, const std::pair<QString, QString> &bases);

} // namespace Remote
