import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 再生位置と音量に使う細い線。つまみは、触れている時だけ出す
Slider {
    id: slider

    property real current: 0
    property color fill: Theme.accent

    implicitHeight: Theme.target
    implicitWidth: 120
    padding: 0
    focusPolicy: Qt.TabFocus
    hoverEnabled: true

    // 動かしている間は、再生側の値で引き戻さない
    Binding on value {
        when: !slider.pressed
        value: slider.current
        restoreMode: Binding.RestoreNone
    }

    background: Item {
        Rectangle {
            id: track
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: slider.hovered || slider.pressed ? 5 : 3
            color: Theme.line
            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                color: slider.fill
            }
        }
    }

    handle: Rectangle {
        x: slider.visualPosition * (slider.width - width)
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        width: 12
        height: 12
        radius: 6
        color: Theme.ink
        visible: slider.enabled && (slider.hovered || slider.pressed || slider.visualFocus)
    }
}
