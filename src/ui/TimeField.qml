pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 0.01 秒までの時刻を打ち込む欄。「1:02.5」「62.5」「-3」
Field {
    id: time
    property real seconds: 0
    property bool negative: false // 負の値も受け取る
    signal written(real seconds)
    signal finished // 打ち終わって、キー操作を画面へ戻す
    implicitWidth: 104
    text: Theme.fineClock(seconds)
    onEditingFinished: {
        const value = Theme.parseClock(text)
        if (!isNaN(value) && (negative || value >= 0) && text !== Theme.fineClock(seconds))
            written(value)
        text = Qt.binding(() => Theme.fineClock(time.seconds))
        finished()
    }
}
