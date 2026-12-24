#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>

// 場所が変わって見つからなくなった曲を、同じ名前のファイルから探し直す
namespace Relocate {

struct Result {
    QHash<QString, QString> found; // 前の場所 → 今の場所
    int unsure = 0;                // 同じ名前がいくつもあって、決められなかった曲
};

// lost と同じ名前のファイルを、folder の奥まで集める。stop が真を返したら途中でやめる
QStringList scan(const QString &folder, const QStringList &lost, const std::function<bool()> &stop = {});

// 同じ名前が複数あれば、上のフォルダの名前まで合うものを選ぶ。決め手が無ければ選ばない
Result match(const QStringList &lost, const QStringList &files);

} // namespace Relocate
