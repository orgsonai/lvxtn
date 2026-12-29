pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 今のフォルダの画像を選び、同じ編集・大きさ・形式の変更をまとめてかける
Rectangle {
    id: view

    required property var session
    readonly property var batch: session.photoBatch
    readonly property var photo: session.photo
    property var files: []
    property var chosen: ({}) // 場所 → true
    readonly property int count: Object.keys(chosen).length
    property var edit: ({})   // 今の編集。無ければ空
    property var parts: []    // その中で使うもの
    property var options: ({})
    property url folder: ""
    property int last: -1     // Shift で続きを選ぶ時の始まり
    readonly property bool wide: width >= 720
    readonly property bool useful: parts.length > 0 || options.longSide > 0 || (options.format ?? "") !== "" || options.keep !== "all"
    signal closed

    // edit は、今の画像にかけている編集。path はその画像
    function begin(record, path) {
        files = session.images()
        chosen = {}
        edit = record
        parts = ["turn", "color", "crop", "marks"].filter(p => has(p))
        options = Object.assign({ longSide: record.longSide ?? 0 }, photo.saveOptions())
        folder = ""
        last = files.indexOf(path)
        forceActiveFocus()
        grid.positionViewAtIndex(Math.max(0, last), GridView.Center)
    }
    function has(part) {
        return part === "turn" ? !!(edit.turns || edit.flipH || edit.flipV || edit.tilt)
             : part === "color" ? Object.values(edit.color ?? {}).some(v => v !== 0 && v !== "")
             : part === "crop" ? edit.crop !== undefined && String(edit.crop) !== "0,0,1,1"
             : (edit.marks ?? []).length > 0
    }
    function choose(key, value) {
        options = Object.assign({}, options, { [key]: value })
    }
    function pick(index, toEnd) {
        const next = Object.assign({}, chosen)
        if (toEnd && last >= 0) {
            for (let i = Math.min(last, index); i <= Math.max(last, index); ++i)
                next[files[i]] = true
        } else if (next[files[index]]) {
            delete next[files[index]]
        } else {
            next[files[index]] = true
        }
        last = index
        chosen = next
    }

    component Label: Text {
        Layout.preferredWidth: 80
        color: Theme.sub
        font.pixelSize: Theme.smallSize
        wrapMode: Text.Wrap
    }

    color: Theme.ground
    Keys.onEscapePressed: closed()

    FolderDialog {
        id: place
        title: qsTr("出来上がりを置くフォルダを選ぶ")
        onAccepted: view.folder = selectedFolder
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 8
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: qsTr("画像をまとめて変える")
                color: Theme.ink
                font.pixelSize: Theme.titleSize
                elide: Text.ElideRight
            }
            FlatButton {
                text: view.count === view.files.length && view.count > 0 ? qsTr("全部外す") : qsTr("全部選ぶ")
                enabled: view.files.length > 0
                onClicked: view.chosen = view.count === view.files.length ? {} : Object.fromEntries(view.files.map(f => [f, true]))
            }
            FlatButton {
                text: qsTr("閉じる")
                glyph: "M7 7l10 10M17 7L7 17"
                onClicked: view.closed()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: view.wide ? 2 : 1
            columnSpacing: 0
            rowSpacing: 0

            GridView {
                id: grid
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                Layout.leftMargin: 12
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                cellWidth: Math.max(1, Math.floor(width / Math.max(1, Math.floor(width / 148))))
                cellHeight: 132
                model: view.files
                ScrollBar.vertical: ScrollBar {}
                delegate: AbstractButton {
                    id: cell
                    required property int index
                    required property string modelData
                    readonly property bool on: view.chosen[modelData] === true
                    width: grid.cellWidth
                    height: grid.cellHeight
                    focusPolicy: Qt.TabFocus
                    text: modelData.slice(modelData.lastIndexOf("/") + 1)
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: on
                    TapHandler {
                        acceptedModifiers: Qt.ShiftModifier
                        onTapped: view.pick(cell.index, true)
                    }
                    TapHandler {
                        acceptedModifiers: Qt.NoModifier
                        onTapped: view.pick(cell.index, false)
                    }
                    Keys.onSpacePressed: view.pick(index, false)
                    contentItem: Item {
                        Image {
                            anchors.fill: parent
                            anchors.margins: 6
                            anchors.bottomMargin: 28
                            source: view.session.folder.packed ? "image://inside/" + encodeURIComponent(cell.modelData)
                                    : "file://" + encodeURI(cell.modelData).replace(/#/g, "%23").replace(/\?/g, "%3F")
                            sourceSize.width: 260
                            asynchronous: true
                            autoTransform: true
                            fillMode: Image.PreserveAspectFit
                            opacity: cell.on ? 1 : 0.55
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 6
                            horizontalAlignment: Text.AlignHCenter
                            text: (cell.on ? "✓ " : "") + cell.text
                            textFormat: Text.PlainText
                            color: cell.on ? Theme.ink : Theme.sub
                            font.pixelSize: Theme.smallSize
                            elide: Text.ElideMiddle
                        }
                    }
                    background: Rectangle {
                        color: cell.on ? Theme.raised : "transparent"
                        border.width: cell.visualFocus ? 2 : 0
                        border.color: Theme.accent
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: grid.count === 0
                    text: qsTr("このフォルダに画像はありません")
                    color: Theme.sub
                    font.pixelSize: Theme.textSize
                }
            }

            Flickable {
                id: side
                Layout.preferredWidth: view.wide ? 340 : -1
                Layout.fillWidth: !view.wide
                Layout.fillHeight: view.wide
                Layout.preferredHeight: view.wide ? -1 : Math.min(body.implicitHeight + 24, view.height * 0.55)
                contentHeight: body.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Rectangle { width: view.wide ? 1 : side.width; height: view.wide ? side.contentHeight + side.height : 1; color: Theme.line }

                ColumnLayout {
                    id: body
                    x: 16
                    y: 12
                    width: parent.width - 32
                    spacing: 4

                    ColumnLayout {
                        Layout.fillWidth: true
                        enabled: !view.batch.running
                        spacing: 4

                        Text {
                            Layout.fillWidth: true
                            visible: repeater.count > 0
                            text: qsTr("今の画像の編集から、かけるもの")
                            color: Theme.sub
                            font.pixelSize: Theme.smallSize
                            wrapMode: Text.Wrap
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 12
                            visible: repeater.count > 0
                            Repeater {
                                id: repeater
                                model: [
                                    { part: "turn", label: qsTr("向きと傾き") }, { part: "color", label: qsTr("色") },
                                    { part: "crop", label: qsTr("切り抜き") }, { part: "marks", label: qsTr("文字・線・ぼかし") }
                                ].filter(p => (view.edit, view.has(p.part)))
                                delegate: CheckRow {
                                    required property var modelData
                                    text: modelData.label
                                    checked: view.parts.includes(modelData.part)
                                    onClicked: {
                                        view.parts = checked ? view.parts.concat([modelData.part])
                                                             : view.parts.filter(p => p !== modelData.part)
                                        checked = Qt.binding(() => view.parts.includes(modelData.part))
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("長い辺") }
                            Choice {
                                Layout.fillWidth: true
                                Accessible.name: qsTr("出来上がりの長い辺")
                                readonly property list<int> usual: [3840, 2560, 1920, 1280, 800]
                                options: [{ value: 0, label: qsTr("縮めない") }]
                                    .concat((view.options.longSide > 0 && !usual.includes(view.options.longSide) ? [view.options.longSide] : [])
                                    .concat(usual).map(n => ({ value: n, label: n + " px" })))
                                current: view.options.longSide ?? 0
                                onPicked: value => view.choose("longSide", value)
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("形式") }
                            Choice {
                                Layout.fillWidth: true
                                Accessible.name: qsTr("保存する形式")
                                options: view.photo.formats()
                                current: view.options.format ?? ""
                                onPicked: value => view.choose("format", value)
                            }
                        }
                        RowLayout {
                            visible: view.options.format !== "png"
                            Label { text: qsTr("画質") }
                            Choice {
                                Layout.fillWidth: true
                                Accessible.name: qsTr("画質")
                                options: [{ value: 97, label: qsTr("高い") }, { value: 92, label: qsTr("ふつう") }, { value: 80, label: qsTr("小さく") }]
                                current: view.options.quality ?? 92
                                onPicked: value => view.choose("quality", value)
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("撮影情報") }
                            Choice {
                                Layout.fillWidth: true
                                Accessible.name: qsTr("撮影情報をどうするか")
                                options: [{ value: "all", label: qsTr("残す") }, { value: "noPlace", label: qsTr("位置情報だけ消す") },
                                          { value: "none", label: qsTr("全部消す") }]
                                current: view.options.keep ?? "all"
                                onPicked: value => view.choose("keep", value)
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("置く場所") }
                            FlatButton {
                                Layout.fillWidth: true
                                text: String(view.folder) ? decodeURIComponent(String(view.folder).split("/").pop()) : view.session.folder.packed ? qsTr("ZIP の隣のフォルダ") : qsTr("元の画像の隣")
                                Accessible.name: qsTr("出来上がりを置くフォルダ")
                                onClicked: place.open()
                            }
                            FlatButton {
                                visible: String(view.folder) !== ""
                                text: view.session.folder.packed ? qsTr("ZIP の隣に戻す") : qsTr("元の画像の隣に戻す")
                                glyph: "M7 7l10 10M17 7L7 17"
                                onClicked: view.folder = ""
                            }
                        }
                    }

                    FlatButton {
                        Layout.topMargin: 8
                        framed: true
                        enabled: view.batch.running || (view.count > 0 && view.useful)
                        text: view.batch.running ? qsTr("止める") : view.count > 0 ? qsTr("%1 枚を作る").arg(view.count) : qsTr("画像を選んでください")
                        onClicked: {
                            if (view.batch.running)
                                view.batch.stop()
                            else
                                view.batch.start(view.files.filter(f => view.chosen[f]), view.edit, view.parts, view.options, view.folder)
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: view.batch.running ? qsTr("%1 / %2 枚").arg(view.batch.done).arg(view.batch.total)
                            : view.batch.total > 0 ? qsTr("%1 枚できました。").arg(view.batch.total - view.batch.problems.length)
                              + (view.batch.problems.length > 0 ? "\n" + qsTr("できなかったもの:") + "\n" + view.batch.problems.join("\n") : "")
                            : !view.useful ? qsTr("変えるものを選びます。編集をかけるには、先に 1 枚を編集してから開きます。")
                            : qsTr("元の画像は変わりません。")
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
