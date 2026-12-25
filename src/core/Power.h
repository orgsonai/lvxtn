#pragma once

#include <QString>

// ノート PC が、電池だけで動いているか
namespace Power {

// 電池の無い機械では、いつも偽。マウスなどの電池は数えない
bool onBattery(const QString &root = QStringLiteral("/sys/class/power_supply"));

} // namespace Power
