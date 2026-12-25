#pragma once

#include <QBuffer>
#include <QByteArray>
#include <QImageReader>
#include <QString>
#include <QStringList>

#include <memory>

// ZIP・CBZ の中の画像を、フォルダの中のファイルのように扱う。
// 中の画像の場所は「/本/巻1.cbz/01/003.jpg」のように書く。取り出したものをディスクには置かない
namespace Book {

bool isBook(const QString &path); // 実在する ZIP・CBZ
// 中の画像の場所を、名前順に。暗号のかかったものと、知らない縮め方のものは入らない
QStringList images(const QString &book);

// path が中の画像なら、本そのものの場所。ふつうのファイルなら空
QString of(const QString &path);
QString folderOf(const QString &path); // 中の画像なら本、ふつうのファイルなら親のフォルダ
bool exists(const QString &path); // ふつうのファイルでも使える
// 中の画像 1 枚。most を渡すと、頭のそれだけ。壊れていれば空
QByteArray read(const QString &path, qint64 most = 0);

// ふつうのファイルでも、中の画像でも、開いて返す。だめなら空
std::unique_ptr<QIODevice> open(const QString &path);
// 中の画像なら本そのもの、ふつうのファイルならそのファイル。日時や書けるかを知りたい時に
QString fileOf(const QString &path);

// ふつうのファイルでも、中の画像でも開ける QImageReader
class Reader
{
public:
    // headOnly は、大きさを知りたいだけの時。中の画像は頭だけを取り出す
    explicit Reader(const QString &path, bool headOnly = false);
    QImageReader *operator->() { return &m_reader; }

private:
    QBuffer m_data;
    QImageReader m_reader;
};

} // namespace Book
