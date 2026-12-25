#include "Spread.h"

namespace {

constexpr QChar between(0x1f); // ファイルの名前にはまず出てこない、区切りのための文字

bool tall(const QSize &size)
{
    return !size.isEmpty() && size.height() > size.width();
}

} // namespace

bool Spread::pairs(const QStringList &files, qsizetype first, const Size &size) const
{
    return on && first >= 0 && first + 1 < files.size() && !(cover && first == 0) && tall(size(files[first]))
        && tall(size(files[first + 1]));
}

qsizetype Spread::next(const QStringList &files, qsizetype at, const Size &size) const
{
    const qsizetype to = at < 0 ? 0 : at + (pairs(files, at, size) ? 2 : 1);
    return to < files.size() ? to : -1;
}

qsizetype Spread::previous(const QStringList &files, qsizetype at, const Size &size) const
{
    if (at <= 0)
        return -1;
    return pairs(files, at - 2, size) ? at - 2 : at - 1;
}

QString Spread::page(const QStringList &files, qsizetype at, const Size &size) const
{
    if (!pairs(files, at, size))
        return files.value(at);
    return leftward ? join(files[at + 1], files[at]) : join(files[at], files[at + 1]);
}

QString Spread::join(const QString &left, const QString &right)
{
    return left + between + right;
}

QStringList Spread::split(const QString &page)
{
    return page.split(between);
}
