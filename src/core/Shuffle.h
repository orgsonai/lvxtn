#pragma once

#include <QString>
#include <QStringList>

// 曲を混ぜて鳴らす順番。1 周の間は同じ曲を 2 度選ばず、鳴らした順に戻ることもできる。
// 並びが途中で変わってもよいよう、先の順番は決めずに 1 曲ずつ選ぶ
class Shuffle
{
public:
    // この曲から新しく混ぜ直す
    void start(const QString &key);
    // step が正なら次、負なら前。all は今鳴らせる曲。もう無ければ空
    QString step(const QStringList &all, int step);
    // 次に step(all, 1) で返す曲。まだ進まない
    QString peek(const QStringList &all);

private:
    void forget(const QStringList &all, bool forward);

    QStringList m_heard; // 鳴らした順。最後は、先に決めた次の曲のこともある
    int m_at = -1;       // 今どこにいるか。前へ戻ると、最後より手前になる
};
