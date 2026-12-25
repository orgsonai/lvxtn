#pragma once

#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

// 2 枚を並べて見る時の組み合わせ。縦長の 2 枚が続く時だけ並べ、横長の絵（初めから見開きのもの）は 1 枚で出す。
// 前から数えず、今の絵とその隣だけで決めるので、途中から見始めても、1 枚ずらしても組み合わせられる
class Spread
{
public:
    using Size = std::function<QSize(const QString &)>;

    bool on = false;
    bool cover = false;    // 1 枚目は表紙として、1 枚で出す
    bool leftward = false; // 右から左へめくる。先に読む方を右に置く

    bool pairs(const QStringList &files, qsizetype first, const Size &size) const; // first と次を並べる
    // もう無ければ -1。at が負（並びの中に無い）なら、先頭から
    qsizetype next(const QStringList &files, qsizetype at, const Size &size) const;
    qsizetype previous(const QStringList &files, qsizetype at, const Size &size) const;
    // 一度に見える分。2 枚なら、左に出すものから join でつないだもの
    QString page(const QStringList &files, qsizetype at, const Size &size) const;

    static QString join(const QString &left, const QString &right);
    static QStringList split(const QString &page); // 1 枚か 2 枚
};
