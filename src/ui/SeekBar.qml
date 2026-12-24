import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 再生位置と音量に使う細い線。つまみは、触れている時だけ出す
Slider {
    id: slider

    property real current: 0
    property color fill: Theme.accent
    property var marks: []         // 線に出す印: [{start, title}]
    // 指している印の番号。無ければ -1
    readonly property int pointed: hover.hovered && !pressed ? markAt(hover.point.position.x) : -1
    signal chosen(real value)      // 押すか動かすかして、ここへ行くと決まった

    function markX(start: real): real { return start / to * width }
    function markAt(x: real): int {
        let best = -1
        let distance = 6
        for (let i = 0; i < marks.length; ++i) {
            const d = Math.abs(markX(marks[i].start) - x)
            if (d < distance) {
                best = i
                distance = d
            }
        }
        return best
    }

    // 印の近くを押した時は、印の所へ合わせる。つまみを引いている間は合わせない
    property int aimed: -1
    onPressedChanged: {
        if (pressed)
            aimed = markAt(hover.point.position.x)
    }
    onMoved: {
        const mark = aimed
        aimed = -1
        chosen(mark >= 0 ? marks[mark].start : value)
    }
    HoverHandler { id: hover }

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
            Repeater {
                model: slider.marks
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    visible: modelData.start > 0 && modelData.start < slider.to
                    x: Math.round(slider.markX(modelData.start)) - 1
                    y: (parent.height - height) / 2
                    width: 2
                    height: slider.pointed === index ? 13 : 9
                    color: slider.pointed === index ? Theme.ink : Theme.sub
                }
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
