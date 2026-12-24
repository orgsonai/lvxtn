import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

TextField {
    id: field

    implicitHeight: Theme.target
    leftPadding: 10
    rightPadding: 10
    color: Theme.ink
    placeholderTextColor: Theme.sub
    selectionColor: Theme.sub
    selectedTextColor: Theme.ground
    font.pixelSize: Theme.textSize
    selectByMouse: true

    background: Rectangle {
        color: "transparent"
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? Theme.sub : Theme.line
    }
}
