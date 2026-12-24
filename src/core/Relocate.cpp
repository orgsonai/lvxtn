#include "Relocate.h"

#include <QDirIterator>
#include <QSet>

namespace Relocate {

namespace {

// 大文字と小文字、濁点の持ち方（Mac で作った名前）の違いは無視する
QString plain(const QString &text)
{
    return text.normalized(QString::NormalizationForm_C).toCaseFolded();
}

QString nameOf(const QString &path)
{
    return plain(path.section(QLatin1Char('/'), -1));
}

// ファイル名より上のフォルダが、下から何段続けて同じか
int sameFolders(const QString &a, const QString &b)
{
    const QStringList left = plain(a).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const QStringList right = plain(b).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    int same = 0;
    for (qsizetype i = 2; i <= left.size() && i <= right.size(); ++i) {
        if (left[left.size() - i] != right[right.size() - i])
            break;
        ++same;
    }
    return same;
}

} // namespace

QStringList scan(const QString &folder, const QStringList &lost, const std::function<bool()> &stop)
{
    QSet<QString> names;
    for (const QString &path : lost)
        names << nameOf(path);
    QStringList files;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (stop && stop())
            break;
        const QString file = it.next();
        if (names.contains(nameOf(file)))
            files << file;
    }
    return files;
}

Result match(const QStringList &lost, const QStringList &files)
{
    struct Pick {
        QString from;
        int score;
        bool tied;
    };
    Result result;
    QHash<QString, Pick> picks; // 見つけたファイル → それを使いたい曲
    const QSet<QString> wanted(lost.cbegin(), lost.cend());
    for (const QString &path : wanted) {
        QString best;
        int score = -1;
        bool tied = false;
        for (const QString &file : files) {
            if (nameOf(file) != nameOf(path))
                continue;
            const int same = sameFolders(path, file);
            if (same == score)
                tied = true;
            if (same > score) {
                best = file;
                score = same;
                tied = false;
            }
        }
        if (score < 0)
            continue;
        if (tied) {
            ++result.unsure;
            continue;
        }
        // 別の 2 曲が同じファイルを指したら、よく合う方だけにする
        const auto other = picks.find(best);
        if (other == picks.end()) {
            picks.insert(best, {path, score, false});
        } else {
            ++result.unsure;
            if (score == other->score)
                other->tied = true;
            else if (score > other->score)
                *other = {path, score, false};
        }
    }
    for (auto it = picks.cbegin(); it != picks.cend(); ++it) {
        if (it->tied)
            ++result.unsure;
        else
            result.found.insert(it->from, it.key());
    }
    return result;
}

} // namespace Relocate
