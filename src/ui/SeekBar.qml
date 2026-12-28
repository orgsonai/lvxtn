import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 再生位置と音量に使う細い線。つまみは、触れている時だけ出す
Slider {
    id: slider

    property real current: 0
    property color fill: Theme.accent
    property bool low: false        // 線を下の端に付ける。画面の一番下に置く時
    property real ahead: 0          // ここまで確保してある。0 なら出さない
    property var marks: []         // 線に出す印: [{start, title}]
    property real loopFrom: -1      // 繰り返す範囲
    property real loopTo: -1
    // 指している印の番号。無ければ -1
    readonly property int pointed: hover.hovered && !pressed ? markAt(hover.point.position.x) : -1
    // 指しているか、引いている所の値。無ければ -1
    readonly property real aim: pressed ? value
        : hover.hovered && width > 0 ? Math.max(0, Math.min(to, hover.point.position.x / width * to)) : -1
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
            y: slider.low ? parent.height - height : (parent.height - height) / 2
            width: parent.width
            height: (slider.hovered || slider.pressed ? 5 : 3) + (slider.low ? 1 : 0) // PlaceLine と同じ太さ
            color: Theme.line
            Rectangle {
                visible: slider.ahead > slider.current
                width: Math.min(1, slider.ahead / slider.to) * parent.width
                height: parent.height
                color: Theme.sub
                opacity: 0.55
            }
            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                color: slider.fill
            }
            // 繰り返す範囲。両端に、印と見分けがつく内向きのかぎを付ける
            Repeater {
                model: [slider.loopFrom, slider.loopTo]
                delegate: Item {
                    id: edge
                    required property int index
                    required property real modelData
                    visible: modelData >= 0
                    x: slider.markX(modelData)
                    y: slider.low ? parent.height - 15 : (parent.height - 15) / 2
                    height: 15
                    Rectangle { x: -1; width: 2; height: parent.height; color: Theme.ink }
                    Repeater {
                        model: [0, 13]
                        delegate: Rectangle {
                            required property int modelData
                            x: edge.index === 0 ? -1 : -5
                            y: modelData
                            width: 6
                            height: 2
                            color: Theme.ink
                        }
                    }
                }
            }
            Repeater {
                model: slider.marks
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    visible: modelData.start > 0 && modelData.start < slider.to
                    x: Math.round(slider.markX(modelData.start)) - 1
                    y: slider.low ? parent.height - height : (parent.height - height) / 2
                    width: 2
                    height: slider.pointed === index ? 13 : 9
                    color: slider.pointed === index ? Theme.ink : Theme.sub
                }
            }
        }
    }

    handle: Rectangle {
        x: slider.visualPosition * (slider.width - width)
        y: slider.low ? slider.height - height : (slider.height - height) / 2
        width: 12
        height: 12
        radius: 6
        color: Theme.ink
        visible: slider.enabled && (slider.hovered || slider.pressed || slider.visualFocus)
    }
}
