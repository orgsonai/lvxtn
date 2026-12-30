pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 登録したフォルダの曲を、アーティスト・アルバム・言葉で探す。フォルダの一覧と同じ場所に出る
Rectangle {
    id: pane

    required property var session
    property Placer placer: null // 見出しを引いて動かす、置き場所
    readonly property var library: session.library
    signal done     // 曲を鳴らした
    signal closed   // フォルダの一覧へ戻る

    function begin() {
        library.start()
        words.forceActiveFocus()
        words.selectAll()
    }

    implicitWidth: 280
    color: Theme.surface

    FolderDialog {
        id: pick
        title: qsTr("曲のあるフォルダを選ぶ（中のフォルダも見ます）")
        currentFolder: StandardPaths.writableLocation(StandardPaths.MusicLocation)
        onAccepted: pane.library.addFolder(selectedFolder)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.rightMargin: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            Layout.topMargin: 2
            spacing: 0
            Grip { placer: pane.placer }
            FlatButton {
                visible: pane.library.inside !== ""
                text: qsTr("戻る")
                glyph: "M19 12H5M11 6l-6 6 6 6"
                onClicked: pane.library.leave()
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: pane.library.inside ? 0 : 8
                text: pane.library.inside || qsTr("曲を探す")
                textFormat: Text.PlainText
                color: Theme.ink
                font.pixelSize: Theme.textSize
                elide: Text.ElideRight
            }
            FlatButton {
                text: qsTr("フォルダ")
                Accessible.name: qsTr("フォルダの一覧へ戻る")
                onClicked: pane.closed()
            }
        }
        Field {
            id: words
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 4
            placeholderText: qsTr("曲名・アーティスト・アルバム")
            Accessible.name: placeholderText
            text: pane.library.words
            onTextEdited: pane.library.words = text
            Keys.onEscapePressed: {
                if (pane.library.words)
                    pane.library.words = ""
                else
                    pane.closed()
            }
        }
        RowLayout {
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            FlatButton {
                text: qsTr("アーティスト")
                on: pane.library.by === "artist"
                enabled: !pane.library.words
                onClicked: pane.library.by = "artist"
            }
            FlatButton {
                text: qsTr("アルバム")
                on: pane.library.by === "album"
                enabled: !pane.library.words
                onClicked: pane.library.by = "album"
            }
            Item { Layout.fillWidth: true }
            FlatButton {
                text: qsTr("登録したフォルダ")
                glyph: "M4 7v11h16V8.5h-8.5L9.5 6H4zM12 11v5M9.5 13.5h5"
                onClicked: places.popup()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: pane.library
            ScrollBar.vertical: ListBar {}
            Connections {
                target: pane.library
                function onPlaceChanged() { list.positionViewAtBeginning() }
            }

            delegate: Rectangle {
                id: row

                required property int index
                required property string kind
                required property string text
                required property string sub
                required property int count
                required property string path
                required property string place
                readonly property bool heading: kind === "heading"
                readonly property bool sounding: kind === "song" && path === pane.session.musicSong && pane.session.hasMusic

                width: list.width
                height: Theme.row
                color: hover.hovered && !heading ? Theme.ground : "transparent"
                Accessible.role: heading ? Accessible.Heading : Accessible.ListItem
                Accessible.name: text + (sub ? " " + sub : "")

                HoverHandler { id: hover }
                TapHandler {
                    enabled: !row.heading
                    onTapped: {
                        if (row.kind === "song") {
                            pane.session.playSongs(pane.library.shownSongs(), row.path)
                            pane.done()
                        } else {
                            pane.library.enter(row.place)
                        }
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: rowMenu.showFor(row.index)
                }

                Column {
                    x: row.kind === "song" ? 24 : 14
                    width: parent.width - x - (count.visible ? count.width + Theme.listBar + 12 : Theme.listBar + 4)
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        width: parent.width
                        text: row.text
                        textFormat: Text.PlainText
                        color: row.sounding ? Theme.accent : row.heading ? Theme.sub : Theme.ink
                        font.pixelSize: row.heading ? Theme.smallSize : Theme.textSize
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        visible: text
                        text: row.sub
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        elide: Text.ElideRight
                    }
                }
                Text {
                    id: count
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.listBar + 4
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.count > 0 && !row.heading
                    text: row.count
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                }
                Rectangle { // アルバムの境目
                    visible: row.heading && row.index > 0
                    width: parent.width
                    height: 1
                    color: Theme.line
                }
            }

            Column {
                anchors.centerIn: parent
                width: parent.width - 32
                spacing: 8
                visible: list.count === 0
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: pane.library.folders.length === 0
                          ? qsTr("曲のあるフォルダを足すと、アーティストやアルバムで探せます。")
                          : pane.library.scanning ? qsTr("フォルダを見ています")
                          : pane.library.words ? qsTr("見つかりません") : qsTr("登録したフォルダに曲がありません")
                    color: Theme.sub
                    font.pixelSize: Theme.textSize
                    wrapMode: Text.Wrap
                }
                FlatButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: pane.library.folders.length === 0
                    framed: true
                    text: qsTr("フォルダを足す")
                    onClicked: pick.open()
                }
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.margins: 8
            Layout.leftMargin: 14
            visible: pane.library.left > 0
            text: qsTr("曲名を読んでいます。あと %1 曲").arg(pane.library.left)
            color: Theme.sub
            font.pixelSize: Theme.smallSize
        }
        FlatButton {
            Layout.margins: 6
            visible: list.count > 0 && (pane.library.inside !== "" || pane.library.words !== "")
            text: qsTr("この並びをプレイリストにする")
            onClicked: pane.session.newPlaylist(pane.library.shownSongs())
        }
    }

    Menu {
        id: rowMenu
        function showFor(index) {
            addMenu.paths = pane.library.songsAt(index)
            addMenu.lists = pane.session.playlists()
            popup()
        }
        MenuItem {
            text: qsTr("今のプレイリストに足す")
            onTriggered: pane.session.addToList(addMenu.paths)
        }
        AddToListMenu { id: addMenu; session: pane.session }
    }
    Menu {
        id: places
        width: 300
        MenuItem { text: qsTr("フォルダを足す"); onTriggered: pick.open() }
        MenuItem {
            text: qsTr("今すぐ見直す")
            enabled: pane.library.folders.length > 0 && !pane.library.scanning
            onTriggered: pane.library.refresh()
        }
        Instantiator {
            model: pane.library.folders
            delegate: MenuItem {
                required property string modelData
                text: qsTr("外す: %1").arg(modelData)
                onTriggered: pane.library.removeFolder(modelData)
            }
            onObjectAdded: (index, object) => places.insertItem(index + 2, object as MenuItem)
            onObjectRemoved: (index, object) => places.removeItem(object as MenuItem)
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
