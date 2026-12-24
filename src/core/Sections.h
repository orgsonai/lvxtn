#pragma once

#include <QList>
#include <QString>

// 動画の区切り（場面の区切り）。頭の時刻だけを持ち、次の区切りの手前までが 1 つ
struct Section
{
    double start = 0;
    QString title; // 名前が無ければ空

    bool operator==(const Section &) const = default;
};

namespace Sections {
// 時刻の順に並べ、使えないものを外す。頭に 1 つあるだけなら、区切りが無いのと同じ
QList<Section> tidy(QList<Section> sections);
// 足す。入った番号を返し、すぐ近くにもうあれば -1。
// 1 つも無い所へ足す時は、頭からそこまでも 1 つの区切りにする
int add(QList<Section> &sections, double start);
// 今いる区切りの番号。最初の区切りより前なら -1
int at(const QList<Section> &sections, double position);
// index 番の区切りの終わり。次の区切りの頭か、動画の終わり
double end(const QList<Section> &sections, int index, double duration);
// 前後の区切りの番号。行き先が無ければ -1。
// 前へは、今の区切りの頭から 3 秒より進んでいれば、まずその頭へ戻る
int step(const QList<Section> &sections, double position, int count);
}
