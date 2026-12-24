import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 選ぶ欄。[{value, label}] を渡し、選ばれたら picked が来る
ComboBox {
    id: choice

    property var options: []
    property var current
    signal picked(var value)

    model: options
    textRole: "label"
    valueRole: "value"
    implicitHeight: Theme.target
    implicitWidth: 150
    focusPolicy: Qt.TabFocus
    font.pixelSize: Theme.textSize
    currentIndex: options.findIndex(o => o.value === current)
    onActivated: picked(currentValue)

    background: Rectangle {
        color: choice.hovered ? Theme.raised : "transparent"
        border.width: choice.visualFocus ? 2 : 1
        border.color: choice.visualFocus ? Theme.accent : Theme.line
    }
    contentItem: Text {
        leftPadding: 10
        rightPadding: 28
        text: choice.displayText
        color: Theme.ink
        font: choice.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
}
