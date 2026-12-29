import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 真ん中が元の値（ふつうは 0）の調整。数字を押すと元の値に戻る
RowLayout {
    id: row

    property string label: ""
    property real current: 0
    property real middle: 0
    property real most: 100 // 真ん中から端まで
    property real step: 1
    property string unit: ""
    property string hint: "" // 名前を指すと出る説明
    signal moved(real value)

    spacing: 8

    Text {
        Layout.preferredWidth: Math.round(96 * Theme.scale)
        text: row.label
        color: Theme.sub
        font.pixelSize: Theme.smallSize
        wrapMode: Text.Wrap // 言語によっては長い
        HoverHandler { id: over; enabled: row.hint !== "" }
        ToolTip.visible: over.hovered
        ToolTip.delay: 400
        ToolTip.text: row.hint
    }
    Slider {
        id: slider
        Layout.fillWidth: true
        implicitHeight: Theme.target
        padding: 0
        from: row.middle - row.most
        to: row.middle + row.most
        stepSize: row.step
        focusPolicy: Qt.TabFocus
        Accessible.name: row.label
        onMoved: row.moved(value)

        Binding on value {
            when: !slider.pressed
            value: row.current
            restoreMode: Binding.RestoreNone
        }
        background: Item {
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                height: 3
                color: Theme.line
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                x: Math.min(0.5, slider.visualPosition) * parent.width
                width: Math.abs(slider.visualPosition - 0.5) * parent.width
                height: 3
                color: Theme.sub
            }
        }
        handle: Rectangle {
            x: slider.visualPosition * (slider.width - width)
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            width: 12
            height: 12
            radius: 6
            color: Theme.ink
            border.width: slider.visualFocus ? 2 : 0
            border.color: Theme.accent
        }
    }
    FlatButton {
        Layout.preferredWidth: 56
        text: (row.current > 0 ? "+" : "") + (row.step < 1 ? row.current.toFixed(1) : Math.round(row.current)) + row.unit
        Accessible.name: qsTr("%1を元に戻す").arg(row.label)
        onClicked: row.moved(row.middle)
    }
}
