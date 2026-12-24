#pragma once

#include "Exif.h"
#include "PhotoEdit.h"

#include <QImage>
#include <QString>
#include <QVariantMap>

// 画像 1 枚の読み書き。1 枚ずつの編集と、まとめての編集の両方が使う。どのスレッドから呼んでもよい
namespace PhotoFile {

struct Options {
    QString format; // jpeg / png / webp / avif など
    int quality = 92;
    Exif::Keep keep = Exif::Keep::All;
};

QImage load(const QString &path, QString *error = nullptr);
QByteArray readAll(const QString &path);
bool animated(const QString &path);

// 形式と画質と撮影情報の選び方: {format, quality, keep}
Options options(const QVariantMap &chosen, const QString &source);
// 空なら元と同じ。書けない形式（GIF や RAW など）は PNG にする
QString formatFor(const QString &source, const QString &wanted);
QString suffixOf(const QString &format);

// 編集を当てたファイルの中身。だめなら空で、理由が error に入る
QByteArray make(const QString &source, const PhotoEdit &edit, const Options &options, QString *error);

} // namespace PhotoFile
