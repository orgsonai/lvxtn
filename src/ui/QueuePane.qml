pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 今のプレイリスト。初めは再生中のものだけが入っていて、足すと、その順に続けて再生する
Rectangle {
    id: pane

    required property var session
    readonly property var list: session.list
    readonly property var prefs: session.preferences.values
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal done
    signal picked(bool listing)
    signal run(string action)

    implicitWidth: 280
    color: Theme.surface

    FileDialog {
        id: addFiles
        title: qsTr("足す動画と曲を選ぶ")
        fileMode: FileDialog.OpenFiles
        onAccepted: pane.session.addUrlsToList(selectedFiles)
    }
    FolderDialog {
        id: addFolder
        title: qsTr("足すフォルダを選ぶ")
        onAccepted: pane.session.addUrlsToList([selectedFolder])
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
        RowLayout {
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            FlatButton { text: qsTr("足す"); onClicked: adding.popup() }
            FlatButton {
                text: qsTr("開く")
                onClicked: {
                    kept.lists = pane.session.playlists()
                    kept.popup()
                }
            }
            FlatButton {
                text: qsTr("残す")
                enabled: rows.count > 0
                on: naming.visible
                onClicked: {
                    naming.visible = !naming.visible
                    if (naming.visible)
                        naming.forceActiveFocus()
                }
            }
            FlatButton {
                text: qsTr("空にする")
                enabled: pane.session.listOwn
                onClicked: pane.session.clearList()
            }
        }
        Field {
            id: naming
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 6
            visible: false
            placeholderText: qsTr("名前を付けて Enter")
            Accessible.name: qsTr("プレイリストの名前")
            onAccepted: {
                if (pane.list.keepAs(text)) {
                    visible = false
                    text = ""
                    pane.done()
                }
            }
            Keys.onEscapePressed: {
                visible = false
                pane.done()
            }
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
            ScrollBar.vertical: ScrollBar {}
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

                width: rows.width
                height: Theme.row
                color: playing ? Theme.raised : hover.hovered || drag.active ? Theme.ground : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: title

                HoverHandler { id: hover }
                TapHandler {
                    onTapped: {
                        pane.session.playListRow(row.index)
                        pane.done()
                    }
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
                    elide: Text.ElideMiddle
                }
                Item {
                    id: end
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    width: 52
                    height: parent.height
                    Text {
                        anchors.fill: parent
                        anchors.rightMargin: 8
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
                        visible: hover.hovered && pane.session.listOwn
                        text: qsTr("外す")
                        glyph: "M8 8l8 8M16 8l-8 8"
                        focusPolicy: Qt.NoFocus
                        onClicked: pane.session.removeFromList(row.index)
                    }
                }
            }

            footer: Item {
                width: rows.width
                height: pane.session.listOwn ? 0 : hint.height
                visible: !pane.session.listOwn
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

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        RowLayout {
            Layout.leftMargin: 6
            Layout.rightMargin: 14
            spacing: 0
            FlatButton {
                text: qsTr("リピート")
                on: pane.prefs["play.repeat"]
                Accessible.role: Accessible.CheckBox
                Accessible.checked: on
                onClicked: pane.run("play.repeat")
            }
            FlatButton {
                text: qsTr("シャッフル")
                on: pane.prefs["music.shuffle"]
                Accessible.role: Accessible.CheckBox
                Accessible.checked: on
                onClicked: pane.run("music.shuffle")
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: pane.list.duration > 0 ? Theme.clock(pane.list.duration) : ""
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                font.features: { "tnum": 1 }
            }
        }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: event => {
            if (event.hasUrls)
                pane.session.addUrlsToList(event.urls)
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
    Menu {
        id: kept
        property var lists: []
        width: 260
        Instantiator {
            model: kept.lists
            delegate: MenuItem {
                required property var modelData
                text: modelData.name
                onTriggered: pane.session.loadList(modelData.path)
            }
            onObjectAdded: (index, object) => kept.insertItem(index, object as MenuItem)
            onObjectRemoved: (index, object) => kept.removeItem(object as MenuItem)
        }
        MenuItem {
            text: qsTr("残したもののフォルダを見る")
            onTriggered: {
                pane.session.showFolder(pane.session.playlistHome)
                pane.picked(false)
            }
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
