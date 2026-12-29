pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 動かすつまみ。値は current が決め、動かしたら moved が来る
Slider {
    id: amount
    property real current: 0
    implicitWidth: 180
    implicitHeight: Theme.target
    focusPolicy: Qt.TabFocus
    Binding on value {
        when: !amount.pressed
        value: amount.current
        restoreMode: Binding.RestoreNone
    }
    background: Rectangle {
        y: (amount.height - height) / 2
        width: amount.width
        height: 3
        color: Theme.line
    }
    handle: Rectangle {
        x: amount.visualPosition * (amount.width - width)
        y: (amount.height - height) / 2
        width: 12
        height: 12
        radius: 6
        color: Theme.ink
        border.width: amount.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
}
