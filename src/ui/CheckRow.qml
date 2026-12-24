pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Lvxtn

// 入 / 切。文字のどこを押してもよい
AbstractButton {
    id: row

    checkable: true
    implicitHeight: Theme.target
    implicitWidth: label.x + label.implicitWidth
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.CheckBox
    Accessible.name: text

    contentItem: Item {
        Rectangle {
            id: box
            anchors.verticalCenter: parent.verticalCenter
            width: 18
            height: 18
            color: row.checked ? Theme.ink : "transparent"
            border.width: row.visualFocus ? 2 : 1
            border.color: row.visualFocus ? Theme.accent : Theme.sub
            Shape {
                anchors.fill: parent
                visible: row.checked
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: Theme.ground
                    strokeWidth: 2
                    fillColor: "transparent"
                    PathSvg { path: "M4 9l3.5 3.5L14 6" }
                }
            }
        }
        Text {
            id: label
            x: box.width + 10
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, row.width - x)
            text: row.text
            color: Theme.ink
            font.pixelSize: Theme.textSize
            elide: Text.ElideRight
        }
    }
}
