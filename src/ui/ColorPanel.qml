pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 今のタブの色。画像でも動画でも同じ
Rectangle {
    id: panel

    required property var tint // ColorState
    required property var preferences
    property bool comparing: compare.pressed
    signal closed

    implicitHeight: body.implicitHeight + 24
    color: Theme.surface

    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle { width: parent.width; height: 1; color: Theme.line }
    Rectangle { width: 1; height: parent.height; color: Theme.line }

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 16
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: body
            width: parent.width
            spacing: 2

            RowLayout {
                Text {
                    Layout.fillWidth: true
                    text: qsTr("色")
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                }
                FlatButton {
                    text: qsTr("閉じる")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.closed()
                }
            }
            Repeater {
                model: [
                    { key: "brightness", label: qsTr("明るさ") },
                    { key: "contrast", label: qsTr("コントラスト") },
                    { key: "gamma", label: qsTr("暗い所") },
                    { key: "saturation", label: qsTr("鮮やかさ") },
                    { key: "temperature", label: qsTr("暖かさ") },
                    { key: "hue", label: qsTr("色合い") }
                ]
                delegate: AdjustRow {
                    required property var modelData
                    Layout.fillWidth: true
                    label: modelData.label
                    current: panel.tint ? panel.tint[modelData.key] : 0
                    onMoved: value => panel.tint[modelData.key] = value
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                FlatButton {
                    id: compare
                    text: qsTr("押している間、元の色")
                    enabled: panel.tint !== null && !panel.tint.plain
                    framed: true
                }
                FlatButton {
                    text: qsTr("全部戻す")
                    enabled: panel.tint !== null && !panel.tint.plain
                    onClicked: panel.tint.reset()
                }
            }
            CheckRow {
                Layout.fillWidth: true
                text: qsTr("次のファイルでも同じ色にする")
                checked: panel.preferences.values["color.keep"]
                onClicked: {
                    panel.preferences.set("color.keep", checked)
                    checked = Qt.binding(() => panel.preferences.values["color.keep"])
                }
            }
        }
    }
}
