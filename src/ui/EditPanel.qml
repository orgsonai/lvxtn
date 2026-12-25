pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 画像の編集。何を変えたかは PhotoEditor が覚え、元の画像には触らない
Rectangle {
    id: panel

    required property var photo // PhotoEditor
    property bool comparing: compare.pressed
    property var options: photo.saveOptions()
    readonly property string kind: photo.pickedKind || photo.tool // 選んだもの、無ければこれから置くもの
    readonly property bool hides: kind === "blur" || kind === "mosaic"
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal run(string action)
    signal done // 文字の欄などを離れて、キー操作を画面へ戻す

    function choose(key, value) {
        const next = Object.assign({}, options)
        next[key] = value
        options = next
    }

    component Label: Text {
        Layout.preferredWidth: 96
        color: Theme.sub
        font.pixelSize: Theme.smallSize
        wrapMode: Text.Wrap
    }
    component Line: Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 8
        Layout.bottomMargin: 8
        implicitHeight: 1
        color: Theme.line
    }

    implicitHeight: body.implicitHeight + 24
    color: Theme.surface

    Connections {
        target: panel.photo
        function onTextPlaced() {
            words.forceActiveFocus()
            words.selectAll()
        }
    }
    FileDialog {
        id: place
        title: qsTr("保存する場所を選ぶ")
        fileMode: FileDialog.SaveFile
        onAccepted: panel.photo.save(panel.options, selectedFile)
    }

    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onClicked: panel.done()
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
            enabled: panel.photo.ready && !panel.photo.saving

            RowLayout {
                spacing: 0
                Grip { placer: panel.placer }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("編集")
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                }
                FlatButton {
                    text: qsTr("1 つ戻す")
                    glyph: "M9 7L4 12l5 5M4 12h10a5 5 0 0 1 5 5v1"
                    enabled: panel.photo.canUndo
                    onClicked: panel.run("edit.undo")
                }
                FlatButton {
                    text: qsTr("やり直す")
                    glyph: "M15 7l5 5-5 5M20 12H10a5 5 0 0 0-5 5v1"
                    enabled: panel.photo.canRedo
                    onClicked: panel.run("edit.redo")
                }
                FlatButton {
                    text: qsTr("編集を終える")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.run("edit.close")
                }
            }

            Flow {
                Layout.fillWidth: true
                Repeater {
                    model: [
                        { tool: "crop", label: qsTr("切り抜き") }, { tool: "text", label: qsTr("文字") },
                        { tool: "line", label: qsTr("線") }, { tool: "arrow", label: qsTr("矢印") },
                        { tool: "blur", label: qsTr("ぼかし") }, { tool: "mosaic", label: qsTr("モザイク") }
                    ]
                    delegate: FlatButton {
                        required property var modelData
                        text: modelData.label
                        on: panel.photo.tool === modelData.tool
                        onClicked: panel.run("edit." + modelData.tool)
                    }
                }
            }

            // 切り抜きと向き
            RowLayout {
                visible: panel.photo.tool === "crop"
                Label { text: qsTr("比率") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("切り抜きの比率")
                    readonly property var all: [
                        { value: "", label: qsTr("自由") }, { value: "same", label: qsTr("元の画像と同じ") },
                        { value: "1:1", label: "1 : 1" }, { value: "4:3", label: "4 : 3" }, { value: "3:4", label: "3 : 4" },
                        { value: "3:2", label: "3 : 2" }, { value: "2:3", label: "2 : 3" },
                        { value: "16:9", label: "16 : 9" }, { value: "9:16", label: "9 : 16" }
                    ]
                    options: all
                    current: panel.photo.ratio
                    onPicked: value => panel.photo.ratio = value
                }
                FlatButton { text: qsTr("全体に戻す"); onClicked: panel.photo.clearCrop() }
            }
            RowLayout {
                visible: panel.photo.tool === "crop"
                spacing: 0
                Label { text: qsTr("向き") }
                FlatButton { text: qsTr("左に回す"); glyph: "M5 5v5h5M5.5 10a7 7 0 1 1-.5 4"; onClicked: panel.run("edit.rotateLeft") }
                FlatButton { text: qsTr("右に回す"); glyph: "M19 5v5h-5M18.5 10a7 7 0 1 0 .5 4"; onClicked: panel.run("edit.rotateRight") }
                FlatButton { text: qsTr("左右を反転"); glyph: "M12 4v16M9 8l-5 8h5zM15 8l5 8h-5z"; onClicked: panel.run("edit.flipH") }
                FlatButton { text: qsTr("上下を反転"); glyph: "M4 12h16M8 9l8-5v5zM8 15l8 5v-5z"; onClicked: panel.run("edit.flipV") }
            }
            AdjustRow {
                Layout.fillWidth: true
                visible: panel.photo.tool === "crop"
                label: qsTr("傾き")
                most: 45
                step: 0.1
                unit: "°"
                current: panel.photo.tilt
                onMoved: value => panel.photo.tilt = value
            }

            // 文字・線・ぼかし
            Text {
                Layout.fillWidth: true
                visible: panel.photo.tool !== "crop" && !panel.photo.picked
                text: panel.photo.tool === "text" ? qsTr("置きたい所を押します。") : qsTr("絵の上を、押したまま動かします。")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
            RowLayout {
                visible: panel.photo.pickedKind === "text"
                Label { text: qsTr("文字") }
                Field {
                    id: words
                    Layout.fillWidth: true
                    Accessible.name: qsTr("置いた文字")
                    text: panel.photo.text
                    onTextEdited: panel.photo.text = text
                    onAccepted: panel.done()
                    Keys.onEscapePressed: panel.done()
                }
            }
            RowLayout {
                visible: panel.photo.tool !== "crop" && !panel.hides
                spacing: 0
                Label { text: qsTr("色") }
                Repeater {
                    model: [
                        { color: "#ffffff", label: qsTr("白") }, { color: "#000000", label: qsTr("黒") },
                        { color: "#ef4444", label: qsTr("赤") }, { color: "#facc15", label: qsTr("黄") },
                        { color: "#22c55e", label: qsTr("緑") }, { color: "#3b82f6", label: qsTr("青") }
                    ]
                    delegate: AbstractButton {
                        id: swatch
                        required property var modelData
                        readonly property bool on: Qt.colorEqual(panel.photo.pen, modelData.color)
                        implicitWidth: 36
                        implicitHeight: Theme.target
                        focusPolicy: Qt.TabFocus
                        Accessible.name: modelData.label
                        onClicked: panel.photo.pen = modelData.color
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                color: swatch.modelData.color
                                border.color: swatch.visualFocus ? Theme.accent : Theme.sub
                                border.width: swatch.visualFocus ? 2 : 1
                            }
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.bottom: parent.bottom
                                width: 20
                                height: 2
                                visible: swatch.on
                                color: Theme.ink
                            }
                        }
                    }
                }
            }
            RowLayout {
                visible: panel.photo.tool !== "crop"
                Label { text: panel.hides ? qsTr("粗さ") : panel.kind === "text" ? qsTr("大きさ") : qsTr("太さ") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("太さや大きさ")
                    options: panel.hides ? [{ value: 0, label: qsTr("細かい") }, { value: 1, label: qsTr("ふつう") }, { value: 2, label: qsTr("粗い") }]
                           : panel.kind === "text" ? [{ value: 0, label: qsTr("小さい") }, { value: 1, label: qsTr("ふつう") }, { value: 2, label: qsTr("大きい") }]
                           : [{ value: 0, label: qsTr("細い") }, { value: 1, label: qsTr("ふつう") }, { value: 2, label: qsTr("太い") }]
                    current: panel.photo.level
                    onPicked: value => panel.photo.level = value
                }
                FlatButton {
                    visible: panel.photo.picked
                    text: qsTr("消す")
                    onClicked: panel.run("edit.remove")
                }
            }

            Line {}
            Repeater {
                model: [
                    { key: "brightness", label: qsTr("明るさ") }, { key: "contrast", label: qsTr("コントラスト") },
                    { key: "gamma", label: qsTr("暗い所") }, { key: "saturation", label: qsTr("鮮やかさ") },
                    { key: "temperature", label: qsTr("暖かさ") }, { key: "hue", label: qsTr("色合い") }
                ]
                delegate: AdjustRow {
                    required property var modelData
                    Layout.fillWidth: true
                    label: modelData.label
                    current: panel.photo.tint[modelData.key]
                    onMoved: value => panel.photo.tint[modelData.key] = value
                }
            }

            Line {}
            RowLayout {
                Label { text: qsTr("長い辺") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("出来上がりの長い辺")
                    readonly property list<int> usual: [3840, 2560, 1920, 1280, 800]
                    options: [{ value: 0, label: qsTr("縮めない") }]
                        .concat((panel.photo.longSide > 0 && !usual.includes(panel.photo.longSide) ? [panel.photo.longSide] : [])
                        .concat(usual).map(n => ({ value: n, label: n + " px" })))
                    current: panel.photo.longSide
                    onPicked: value => panel.photo.longSide = value
                }
                Field {
                    Layout.preferredWidth: 96
                    Accessible.name: qsTr("長い辺を数字で決める")
                    placeholderText: qsTr("数字で")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 30000 }
                    onAccepted: {
                        panel.photo.longSide = Number(text)
                        clear()
                        panel.done()
                    }
                }
            }
            Text {
                Layout.leftMargin: 104
                text: qsTr("出来上がり %1 × %2").arg(panel.photo.output.width).arg(panel.photo.output.height)
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                font.features: { "tnum": 1 }
            }

            Line {}
            RowLayout {
                Label { text: qsTr("形式") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("保存する形式")
                    options: panel.photo.formats()
                    current: panel.options.format
                    onPicked: value => panel.choose("format", value)
                }
                Choice {
                    implicitWidth: 112
                    visible: panel.options.format !== "png"
                    Accessible.name: qsTr("画質")
                    options: [{ value: 97, label: qsTr("高い") }, { value: 92, label: qsTr("ふつう") }, { value: 80, label: qsTr("小さく") }]
                    current: panel.options.quality
                    onPicked: value => panel.choose("quality", value)
                }
            }
            RowLayout {
                Label { text: qsTr("撮影情報") }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("撮影情報をどうするか")
                    options: [{ value: "all", label: qsTr("残す") }, { value: "noPlace", label: qsTr("位置情報だけ消す") },
                              { value: "none", label: qsTr("全部消す") }]
                    current: panel.options.keep
                    onPicked: value => panel.choose("keep", value)
                }
            }
            Text {
                Layout.fillWidth: true
                visible: ["webp", "avif"].includes(panel.options.format || panel.photo.path.split(".").pop().toLowerCase()) && panel.options.keep !== "none"
                text: qsTr("この形式には、撮影情報は入りません。")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 8
                FlatButton {
                    text: panel.photo.saving ? qsTr("保存しています") : qsTr("別名で保存")
                    framed: true
                    onClicked: panel.photo.save(panel.options)
                }
                FlatButton {
                    text: qsTr("場所を選んで保存")
                    onClicked: {
                        place.selectedFile = panel.photo.suggested(panel.options)
                        place.open()
                    }
                }
                FlatButton {
                    enabled: panel.photo.canOverwrite
                    text: qsTr("上書きする")
                    onClicked: panel.photo.overwrite(panel.options)
                }
                FlatButton {
                    id: compare
                    text: qsTr("押している間、出来上がり")
                }
                FlatButton {
                    text: qsTr("ほかの画像にも")
                    onClicked: panel.run("image.batch")
                }
                FlatButton {
                    enabled: !panel.photo.untouched
                    text: qsTr("編集を全部戻す")
                    onClicked: panel.photo.reset()
                }
                FlatButton {
                    visible: panel.photo.overwritten
                    text: qsTr("上書きする前の画像に戻す")
                    onClicked: panel.photo.restoreOriginal()
                }
            }
        }
    }
}
