pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 今のタブの色。画像でも動画でも同じ
Rectangle {
    id: panel

    required property var tint // ColorState
    required property var preferences
    required property var book // ColorBook
    property bool comparing: compare.pressed
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal closed
    signal failed(string reason)
    signal profilePicked(url file) // 空なら外す

    component Label: Text {
        Layout.preferredWidth: 96
        color: Theme.sub
        font.pixelSize: Theme.smallSize
    }
    FileDialog {
        id: pickLut
        title: qsTr("LUT のファイルを選ぶ")
        nameFilters: [qsTr("LUT (*.cube *.CUBE)"), qsTr("すべて (*)")]
        onAccepted: {
            const reason = panel.tint?.useLut(selectedFile) ?? ""
            if (reason)
                panel.failed(reason)
        }
    }

    FileDialog {
        id: pickProfile
        title: qsTr("モニターの色のファイルを選ぶ")
        nameFilters: [qsTr("モニターの色 (*.icc *.icm *.ICC *.ICM)"), qsTr("すべて (*)")]
        onAccepted: panel.profilePicked(selectedFile)
    }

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
                Grip { placer: panel.placer }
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
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 8
                Layout.bottomMargin: 8
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                Label { text: "LUT" }
                FlatButton {
                    Layout.fillWidth: true
                    text: panel.tint?.lutName || qsTr("ファイルから選ぶ（.cube）")
                    Accessible.name: qsTr("LUT を選ぶ")
                    onClicked: pickLut.open()
                }
                FlatButton {
                    visible: (panel.tint?.lut ?? "") !== ""
                    text: qsTr("LUT を外す")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.tint.useLut("")
                }
            }
            RowLayout {
                Label { text: qsTr("残した色") }
                Flow {
                    id: names
                    Layout.fillWidth: true
                    spacing: 8
                    property bool naming: false
                    readonly property var all: panel.book.names
                    readonly property string now: all.length > 0 && panel.tint ? panel.book.nameOf(panel.tint.values) : ""
                    function keep() {
                        if (!wanted.text.trim())
                            return
                        panel.book.save(wanted.text, panel.tint.values)
                        naming = false
                    }
                    Choice {
                        visible: names.all.length > 0 && !names.naming
                        Accessible.name: qsTr("名前を付けて残した色")
                        options: names.all.map(n => ({ value: n, label: n }))
                        current: names.now
                        displayText: names.now || qsTr("選ぶ")
                        onPicked: value => panel.tint.setValues(panel.book.named(value))
                    }
                    FlatButton {
                        visible: !names.naming && !names.now
                        enabled: panel.tint !== null && !panel.tint.plain
                        text: qsTr("今の色を残す")
                        onClicked: {
                            wanted.text = ""
                            names.naming = true
                            wanted.forceActiveFocus()
                        }
                    }
                    FlatButton {
                        visible: !names.naming && names.now
                        text: qsTr("消す")
                        Accessible.name: qsTr("残した色「%1」を消す").arg(names.now)
                        onClicked: panel.book.remove(names.now)
                    }
                    Field {
                        id: wanted
                        visible: names.naming
                        width: parent.width
                        placeholderText: qsTr("名前（例: 夜の映画）")
                        onAccepted: names.keep()
                        Keys.onEscapePressed: names.naming = false
                    }
                    FlatButton {
                        visible: names.naming
                        enabled: wanted.text.trim() !== ""
                        text: names.all.includes(wanted.text.trim()) ? qsTr("上書きする") : qsTr("残す")
                        onClicked: names.keep()
                    }
                    FlatButton { visible: names.naming; text: qsTr("やめる"); onClicked: names.naming = false }
                }
            }
            RowLayout {
                id: next
                readonly property var item: panel.preferences.items.find(i => i.key === "color.next")
                Label { text: qsTr("次のファイル") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: next.item.label
                    options: next.item.options
                    current: panel.preferences.values["color.next"]
                    onPicked: value => panel.preferences.set("color.next", value)
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 8
                Layout.bottomMargin: 8
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                id: screenColor
                readonly property string profile: panel.preferences.values["look.screenProfile"]
                Label { text: qsTr("モニター") }
                FlatButton {
                    Layout.fillWidth: true
                    text: screenColor.profile ? screenColor.profile.split("/").pop() : qsTr("ファイルから選ぶ（.icc）")
                    Accessible.name: qsTr("モニターの色のファイルを選ぶ")
                    onClicked: pickProfile.open()
                }
                FlatButton {
                    visible: screenColor.profile !== ""
                    text: qsTr("モニターの色のファイルを外す")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.profilePicked("")
                }
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("モニターを測って作ったファイルがある時に使います。デスクトップの設定でもう使っているなら、選ばないでください。二重にかかります。")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
        }
    }
}
