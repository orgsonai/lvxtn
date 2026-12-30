pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// プレイリスト。上に並びの名前、下に選んだ並びの中身。
// 「今のプレイリスト」は、初めは再生中のものだけが入っていて、足すと、その順に続けて再生する
Rectangle {
    id: pane

    required property var session
    readonly property var list: session.shown
    readonly property bool basic: list === session.list // 今のプレイリストを出している
    readonly property bool owned: !basic || session.listOwn
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal done
    signal picked(bool listing)
    signal run(string action)
    signal opened(string file) // タブで開く
    signal convertAsked // 出している並びを、まとめて変換したい
    signal joinAsked // 出している並びの曲を、つなぎたい

    implicitWidth: 280
    color: Theme.surface

    FileDialog {
        id: addFiles
        title: qsTr("足す動画と曲を選ぶ")
        fileMode: FileDialog.OpenFiles
        onAccepted: pane.session.addUrlsToShown(selectedFiles)
    }
    FolderDialog {
        id: addFolder
        title: qsTr("足すフォルダを選ぶ")
        onAccepted: pane.session.addUrlsToShown([selectedFolder])
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: event => {
            if (event.hasUrls)
                pane.session.addUrlsToShown(event.urls)
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.rightMargin: 1
        spacing: 0

        PaneTabs {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            Layout.topMargin: 2
            session: pane.session
            placer: pane.placer
            listing: true
            onPicked: listing => pane.picked(listing)
        }
        // 並びの名前。多ければ、この中で送る
        ListView {
            id: names
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Math.max(Theme.target * 3, pane.height * 0.34))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: pane.session.kept
            ScrollBar.vertical: ListBar {}
            header: NameRow { label: qsTr("今のプレイリスト"); file: ""; here: pane.basic }
            delegate: NameRow {
                required property var modelData
                label: modelData.name
                file: modelData.path
                here: !pane.basic && pane.list.file === file
            }
        }
        RowLayout {
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            FlatButton {
                text: qsTr("新しく作る")
                on: naming.visible && naming.what === "new"
                onClicked: naming.ask("new", "", "")
            }
            FlatButton {
                visible: pane.basic
                text: qsTr("名前を付けて残す")
                enabled: rows.count > 0
                on: naming.visible && naming.what === "keep"
                onClicked: naming.ask("keep", "", "")
            }
        }
        Field {
            id: naming
            property string what: "" // new・keep・rename
            property string file: ""
            function ask(kind, target, words) {
                if (visible && what === kind && file === target) {
                    visible = false
                    pane.done()
                    return
                }
                what = kind
                file = target
                text = words
                visible = true
                forceActiveFocus()
                selectAll()
            }
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 6
            visible: false
            placeholderText: qsTr("名前を付けて Enter")
            Accessible.name: qsTr("プレイリストの名前")
            onAccepted: {
                if (text.trim() === "")
                    return
                const made = what === "new" ? pane.session.createKept(text) !== ""
                           : what === "keep" ? pane.session.keepList(text)
                                             : pane.session.renameKept(file, text)
                if (made) {
                    visible = false
                    pane.done()
                }
            }
            Keys.onEscapePressed: {
                visible = false
                pane.done()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            FlatButton { text: qsTr("足す"); onClicked: adding.popup() }
            FlatButton {
                visible: pane.basic
                text: qsTr("空にする")
                enabled: pane.session.listOwn
                onClicked: pane.session.clearList()
            }
            FlatButton {
                visible: !pane.basic
                text: qsTr("タブで開く")
                onClicked: pane.opened(pane.list.file)
            }
            FlatButton {
                text: qsTr("まとめて変換")
                enabled: rows.count > 0
                onClicked: pane.convertAsked()
            }
            FlatButton {
                text: qsTr("曲をつなぐ")
                enabled: rows.count > 0
                onClicked: pane.joinAsked()
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 6
            visible: text
            text: rows.count > 0 ? qsTr("%1 個　%2").arg(rows.count).arg(Theme.clock(pane.list.duration)) : ""
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 6
            visible: text
            text: pane.list.message
            textFormat: Text.PlainText
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

        ListView {
            id: rows
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: pane.list
            ScrollBar.vertical: ListBar {}
            Connections {
                target: pane.list
                function onCurrentChanged() {
                    if (pane.list.current >= 0)
                        rows.positionViewAtIndex(pane.list.current, ListView.Contain)
                }
            }

            delegate: Rectangle {
                id: row

                required property int index
                required property string title
                required property string artist
                required property real duration
                required property bool missing
                required property bool playing
                required property string path

                width: rows.width
                height: Theme.row
                color: playing ? Theme.chosen : hover.hovered || drag.active ? Theme.ground : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: title

                HoverHandler { id: hover }
                TapHandler {
                    onTapped: {
                        pane.session.playShownRow(row.index)
                        pane.done()
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: songMenu.showFor(row.index, row.path, row.missing)
                }
                // 引くと並べ替え
                DragHandler {
                    id: drag
                    target: null
                    dragThreshold: 6
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                    onCentroidChanged: {
                        if (!active)
                            return
                        const y = row.mapToItem(rows.contentItem, 1, centroid.position.y).y
                        const to = rows.indexAt(1, y)
                        if (to >= 0 && to !== row.index)
                            pane.list.moveTo(row.index, to)
                    }
                }
                Text {
                    id: number
                    width: 34
                    height: parent.height
                    horizontalAlignment: Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    text: row.index + 1
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                    font.features: { "tnum": 1 }
                }
                Text {
                    anchors.left: number.right
                    anchors.leftMargin: 10
                    anchors.right: end.left
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    text: row.artist ? row.title + "　" + row.artist : row.title
                    textFormat: Text.PlainText
                    color: row.missing ? Theme.danger : row.playing ? Theme.accent : Theme.ink
                    font.pixelSize: Theme.textSize
                    elide: Theme.cut
                }
                Item {
                    id: end
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.listBar
                    width: 52
                    height: parent.height
                    Text {
                        anchors.fill: parent
                        anchors.rightMargin: 4
                        visible: !remove.visible
                        horizontalAlignment: Text.AlignRight
                        verticalAlignment: Text.AlignVCenter
                        text: row.duration > 0 ? Theme.clock(row.duration) : ""
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        font.features: { "tnum": 1 }
                    }
                    FlatButton {
                        id: remove
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        visible: hover.hovered && pane.owned
                        text: qsTr("外す")
                        glyph: "M8 8l8 8M16 8l-8 8"
                        focusPolicy: Qt.NoFocus
                        onClicked: pane.session.removeFromShown(row.index)
                    }
                }
            }

            footer: Item {
                width: rows.width
                height: visible ? hint.height : 0
                visible: !pane.owned || rows.count === 0
                Text {
                    id: hint
                    width: parent.width
                    padding: 14
                    text: qsTr("動画・曲・フォルダをここに落とすと、続けて再生する並びになります。")
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                    wrapMode: Text.Wrap
                }
            }
        }

        ModeRow {
            Layout.fillWidth: true
            session: pane.session
            onRun: action => pane.run(action)
        }
    }

    component NameRow: Rectangle {
        id: name
        property string label
        property string file
        property bool here: false
        width: names.width
        height: Theme.target
        color: here ? Theme.chosen : nameHover.hovered ? Theme.ground : "transparent"
        Accessible.role: Accessible.ListItem
        Accessible.name: label
        HoverHandler { id: nameHover }
        TapHandler {
            onTapped: {
                naming.visible = false
                pane.session.showKept(name.file)
            }
        }
        TapHandler {
            enabled: name.file !== ""
            acceptedButtons: Qt.RightButton
            onTapped: {
                nameMenu.file = name.file
                nameMenu.label = name.label
                nameMenu.popup()
            }
        }
        Text {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: more.visible ? Theme.listBar + 40 : Theme.listBar + 4
            verticalAlignment: Text.AlignVCenter
            text: name.label
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.textSize
            elide: Text.ElideRight
        }
        FlatButton {
            id: more
            anchors.right: parent.right
            anchors.rightMargin: Theme.listBar
            anchors.verticalCenter: parent.verticalCenter
            width: 36
            visible: name.file !== "" && (nameHover.hovered || name.here)
            text: qsTr("名前を変える・捨てる")
            glyph: "M6 12h.01M12 12h.01M18 12h.01"
            focusPolicy: Qt.NoFocus
            onClicked: {
                nameMenu.file = name.file
                nameMenu.label = name.label
                nameMenu.popup()
            }
        }
        // 一覧や外から引いて来たものを、名前の上へ落としても足せる
        DropArea {
            id: nameDrop
            anchors.fill: parent
            onDropped: event => {
                if (event.hasUrls) {
                    pane.session.showKept(name.file)
                    pane.session.addUrlsToShown(event.urls)
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: nameDrop.containsDrag
            color: "transparent"
            border.width: 2
            border.color: Theme.ink
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: drop.containsDrag
        color: "transparent"
        border.width: 2
        border.color: Theme.ink
    }

    Menu {
        id: adding
        MenuItem { text: qsTr("動画と曲を足す"); onTriggered: addFiles.open() }
        MenuItem { text: qsTr("フォルダを足す"); onTriggered: addFolder.open() }
    }
    // 並びの曲の右クリック
    Menu {
        id: songMenu
        property int row: -1
        property string path: ""
        property bool missing: false
        function showFor(row: int, path: string, missing: bool) {
            songMenu.row = row
            songMenu.path = path
            songMenu.missing = missing
            songAdd.paths = [path]
            songAdd.lists = pane.session.playlists().filter(l => l.path !== pane.list.file)
            popup()
        }
        MenuItem {
            text: qsTr("ここから鳴らす")
            enabled: !songMenu.missing
            onTriggered: {
                pane.session.playShownRow(songMenu.row)
                pane.done()
            }
        }
        MenuItem {
            text: qsTr("新しいタブで開く")
            enabled: !songMenu.missing
            onTriggered: pane.session.open(songMenu.path, true)
        }
        MenuItem {
            text: qsTr("今のプレイリストに足す")
            visible: !pane.basic // 今のプレイリストを出している時は、そこにある
            height: visible ? implicitHeight : 0
            enabled: !songMenu.missing
            onTriggered: pane.session.addToList([songMenu.path])
        }
        AddToListMenu {
            id: songAdd
            session: pane.session
        }
        MenuItem {
            text: qsTr("入っているフォルダを開く")
            enabled: songMenu.path.startsWith("/") && !songMenu.missing
            onTriggered: Qt.openUrlExternally("file://" + songMenu.path.slice(0, songMenu.path.lastIndexOf("/") + 1).split("/").map(encodeURIComponent).join("/"))
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("外す")
            enabled: pane.owned
            onTriggered: pane.session.removeFromShown(songMenu.row)
        }
    }
    Menu {
        id: nameMenu
        property string file: ""
        property string label: ""
        MenuItem { text: qsTr("タブで開く"); onTriggered: pane.opened(nameMenu.file) }
        MenuItem { text: qsTr("名前を変える"); onTriggered: naming.ask("rename", nameMenu.file, nameMenu.label) }
        MenuItem { text: qsTr("ゴミ箱へ移す"); onTriggered: pane.session.deleteKept(nameMenu.file) }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
