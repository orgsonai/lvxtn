#pragma once

#include "Sections.h"

#include <QByteArray>
#include <QStringList>

// 区切りの入っていない動画から、区切りになりそうな所を探す。
// 暗転・無音・場面の切り替わりを ffmpeg で調べ、重なった所だけを選ぶ
namespace SectionSearch {
QStringList arguments(const QString &path);
// 途中までの返事から、調べ終わった秒数。分からなければ -1
double progress(const QByteArray &output);
// 見つけた区切り。頭の 0 秒も入る。1 つも無ければ空
QList<Section> parse(const QByteArray &log, double duration, bool sound);
}
