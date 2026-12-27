pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import Lvxtn

// 左の一覧。今のフォルダにあるものを、種類を分けずに並べる
Rectangle {
    id: pane

    required property var session
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal done // 画面へ戻る
    signal run(string action)
    function askPlace() { places.begin() }
    signal searchAsked // 曲を探したい
    signal picked(bool listing) // プレイリストへ切り替えたい

    implicitWidth: 280
    color: Theme.surface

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
            onPicked: listing => pane.picked(listing)
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            Grip { placer: pane.placer }
            FlatButton {
                text: qsTr("上のフォルダへ")
                glyph: "M12 19V6M6 12l6-6 6 6"
                onClicked: pane.session.showParentFolder()
            }
            Text {
                Layout.fillWidth: true
                text: pane.session.folder.name
                textFormat: Text.PlainText
                color: Theme.ink
                font.pixelSize: Theme.textSize
                elide: Theme.cut
            }
            FlatButton {
                text: qsTr("ネットワークの場所を開く")
                glyph: "M4 5h16v5H4zM12 10v5M4 18h5M15 18h5M9 15.500h6v5H9z"
                on: places.visible
                onClicked: places.visible ? places.visible = false : pane.askPlace()
            }
            FlatButton {
                text: qsTr("曲を探す")
                glyph: "M10.5 4.5a6 6 0 1 1 0 12 6 6 0 0 1 0-12M15 15l5 5"
                onClicked: pane.searchAsked()
            }
        }
        PlaceBox {
            id: places
            Layout.fillWidth: true
            session: pane.session
            onDone: pane.done()
        }
        Field {
            id: filter
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 8
            placeholderText: qsTr("絞り込み")
            Accessible.name: placeholderText
            text: pane.session.folder.filter
            onTextEdited: pane.session.folder.filter = text
            Keys.onEscapePressed: {
                pane.session.folder.filter = ""
                pane.done()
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
            model: pane.session.folder
            ScrollBar.vertical: ScrollBar {}

            function showCurrent() {
                for (let i = 0; i < count; ++i) {
                    if (model.data(model.index(i, 0), Qt.UserRole + 2) === pane.session.path) {
                        positionViewAtIndex(i, ListView.Contain)
                        return
                    }
                }
            }
            Connections {
                target: pane.session
                function onStageChanged() { Qt.callLater(list.showCurrent) }
            }

            delegate: Rectangle {
                id: row

                required property string name
                required property string path
                required property url url
                required property string kind
                required property double stamp
                readonly property bool sounding: path === pane.session.musicPath && pane.session.hasMusic

                width: list.width
                height: Theme.row
                color: path === pane.session.path ? Theme.raised : hover.hovered ? Theme.ground : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: name

                HoverHandler { id: hover }
                // 引いて、プレイリストや並べた画面へ落とせる。ZIP・CBZ の中のものは、ファイルではないので引けない
                Drag.active: carry.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction
                Drag.mimeData: { "text/uri-list": String(row.url) + "\r\n" }
                DragHandler {
                    id: carry
                    target: null
                    enabled: !pane.session.folder.packed
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad // 指で触る画面では、送る動きと重なる
                    dragThreshold: 6
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                }
                // フォルダは、設定に関わらず今のタブで移る。何も開いていないタブがあれば、そこに開く
                readonly property bool fresh: kind !== "folder" && pane.session.path !== ""
                    && pane.session.preferences.values["open.inside"] === "tab"
                function openIn(newTab: bool) {
                    pane.session.open(path, newTab)
                    pane.done()
                }
                TapHandler {
                    acceptedModifiers: Qt.NoModifier
                    onTapped: row.openIn(row.fresh)
                }
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: row.openIn(!row.fresh)
                }
                TapHandler {
                    acceptedButtons: Qt.MiddleButton
                    onTapped: row.openIn(true)
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: rowMenu.showFor(row.path, row.kind)
                }

                Image {
                    id: small
                    x: 12
                    width: 44
                    height: 32
                    anchors.verticalCenter: parent.verticalCenter
                    source: row.kind === "image" && pane.session.folder.packed ? "image://inside/" + encodeURIComponent(row.path)
                            : row.kind === "image" ? row.url + "#" + row.stamp // 中身が替わったら読み直す
                            : row.kind === "video" ? "image://video/" + encodeURIComponent(row.path) : ""
                    sourceSize.width: 88
                    asynchronous: true
                    autoTransform: true
                    fillMode: Image.PreserveAspectCrop
                    // 画像と見分ける印
                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        width: 14
                        height: 14
                        visible: row.kind === "video" && small.status === Image.Ready
                        color: "#b0000000"
                        Shape {
                            anchors.fill: parent
                            ShapePath {
                                strokeColor: "transparent"
                                fillColor: "white"
                                PathSvg { path: "M5 3.5l5.5 3.5L5 10.5z" }
                            }
                        }
                    }
                }
                KindIcon {
                    x: 22
                    anchors.verticalCenter: parent.verticalCenter
                    visible: small.status !== Image.Ready
                    kind: row.kind
                    ink: row.sounding ? Theme.accent : Theme.sub
                }
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 66
                    anchors.rightMargin: 14
                    verticalAlignment: Text.AlignVCenter
                    text: row.name
                    textFormat: Text.PlainText
                    color: row.sounding ? Theme.accent : Theme.ink
                    font.pixelSize: Theme.textSize
                    elide: Theme.cut
                }
            }

            Text {
                anchors.centerIn: parent
                visible: list.count === 0
                text: pane.session.folder.loading ? qsTr("読み込んでいます") : pane.session.folder.filter ? qsTr("見つかりません") : qsTr("開けるものがありません")
                color: Theme.sub
                font.pixelSize: Theme.textSize
            }
        }
        ModeRow {
            Layout.fillWidth: true
            session: pane.session
            onRun: action => pane.run(action)
        }
    }

    Menu {
        id: rowMenu

        property string path: ""
        property bool addable: false

        function showFor(path, kind) {
            rowMenu.path = path
            addable = kind === "audio" || kind === "video" || kind === "folder" || kind === "playlist"
            addMenu.paths = [path]
            addMenu.lists = pane.session.playlists().filter(l => l.path !== path)
            popup()
        }

        MenuItem {
            text: qsTr("新しいタブで開く")
            onTriggered: pane.session.open(rowMenu.path, true)
        }
        AddToListMenu {
            id: addMenu
            session: pane.session
            enabled: rowMenu.addable
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
