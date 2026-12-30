pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// プレイリスト。曲の並び、音量揃え、まとめて変換
Rectangle {
    id: view

    required property var session
    required property var playlist
    signal joinAsked // この並びの曲を 1 つにつなぎたい
    property bool converting: false
    readonly property var encoder: playlist.encoder
    // 変換の進み具合を見ている間は、音量の代わりに出す
    readonly property bool showJobs: encoder.total > 0

    color: Theme.ground

    function lufs(value: real): string {
        return value === 0 ? "" : value <= -70 ? qsTr("無音") : value.toFixed(1)
    }
    function decibel(value: real): string {
        return (value > 0 ? "+" : value < 0 ? "−" : "±") + Math.abs(value).toFixed(1) + " dB"
    }

    FileDialog {
        id: addFiles
        title: qsTr("足す曲を選ぶ")
        fileMode: FileDialog.OpenFiles
        onAccepted: view.playlist.add(selectedFiles)
    }
    FolderDialog {
        id: addFolder
        title: qsTr("足すフォルダを選ぶ")
        onAccepted: view.playlist.add([selectedFolder])
    }
    function findMissing() {
        if (playlist.missingCount > 0 && !playlist.searching)
            searchFolder.open()
    }
    FolderDialog {
        id: searchFolder
        title: qsTr("探すフォルダを選ぶ（中のフォルダも探します）")
        onAccepted: view.playlist.findMissing(selectedFolder)
    }
    FileDialog {
        id: exportFile
        title: qsTr("プレイリストを書き出す")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "m3u8"
        nameFilters: [qsTr("プレイリスト (*.m3u8)")]
        onAccepted: view.playlist.exportTo(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 名前と、並びに対してすること
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 8
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            spacing: 4

            TextInput {
                id: nameField
                width: Math.max(60, Math.min(implicitWidth + 16, parent.width))
                height: Theme.target
                verticalAlignment: TextInput.AlignVCenter
                text: view.playlist.name
                color: Theme.ink
                font.pixelSize: Theme.titleSize
                clip: true
                selectByMouse: true
                Accessible.name: qsTr("プレイリストの名前")
                onEditingFinished: {
                    view.playlist.rename(text)
                    text = Qt.binding(() => view.playlist.name)
                    focus = false
                }
                Keys.onEscapePressed: {
                    text = Qt.binding(() => view.playlist.name)
                    focus = false
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.sub
                    visible: nameField.activeFocus || titleHover.hovered
                }
                HoverHandler { id: titleHover }
            }
            Text {
                height: Theme.target
                verticalAlignment: Text.AlignVCenter
                rightPadding: 12
                text: qsTr("%1 曲　%2").arg(view.playlist.count).arg(Theme.clock(view.playlist.duration))
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                font.features: { "tnum": 1 }
            }
            FlatButton { text: qsTr("曲を足す"); onClicked: addFiles.open() }
            FlatButton { text: qsTr("フォルダを足す"); onClicked: addFolder.open() }
            FlatButton {
                text: qsTr("重複を選ぶ")
                enabled: view.playlist.count > 1
                onClicked: view.playlist.selectDuplicates()
            }
            FlatButton {
                text: qsTr("外す")
                enabled: view.playlist.selectedCount > 0
                onClicked: view.playlist.removeSelected()
            }
            FlatButton {
                text: qsTr("書き出す")
                enabled: view.playlist.count > 0
                onClicked: exportFile.open()
            }
            FlatButton {
                visible: view.playlist.missingCount > 0
                enabled: !view.playlist.searching
                text: enabled ? qsTr("見つからない %1 曲を探す").arg(view.playlist.missingCount) : qsTr("探しています…")
                onClicked: view.findMissing()
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 8
            visible: text
            text: view.playlist.message
            textFormat: Text.PlainText
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 88
            // 細い窓で変換の設定を開いている間は、設定に場所をゆずる
            visible: !(view.converting && view.width < 560 && !view.encoder.running)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.playlist
            ScrollBar.vertical: ListBar {}

            Connections {
                target: view.playlist
                function onSelectionChanged() {
                    const row = view.playlist.focusRow()
                    if (row >= 0)
                        list.positionViewAtIndex(row, ListView.Contain)
                }
            }

            delegate: Rectangle {
                id: song

                required property int index
                required property string title
                required property string artist
                required property real duration
                required property bool missing
                required property bool selected
                required property bool playing
                required property real lufs
                required property real gain
                required property int job // 0 無し 1 待ち 2 作成中 3 済み 4 失敗 5 止めた
                required property real progress
                required property string note
                required property string path

                width: list.width
                height: Theme.row + 4
                color: selected ? Theme.chosen : hover.hovered ? Theme.surface : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: title

                HoverHandler { id: hover }
                TapHandler {
                    acceptedModifiers: Qt.NoModifier
                    onTapped: view.playlist.select(song.index, Qt.NoModifier)
                    onDoubleTapped: view.session.playRow(song.index)
                }
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: view.playlist.select(song.index, Qt.ControlModifier)
                }
                TapHandler {
                    acceptedModifiers: Qt.ShiftModifier
                    onTapped: view.playlist.select(song.index, Qt.ShiftModifier)
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: {
                        if (!song.selected)
                            view.playlist.select(song.index, Qt.NoModifier)
                        rowMenu.showFor(song.index, song.path, song.missing)
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 4
                    anchors.rightMargin: Theme.listBar + 4
                    spacing: Theme.gap

                    // つかんで並べ替える所
                    Item {
                        implicitWidth: 28
                        Layout.fillHeight: true
                        Text {
                            anchors.centerIn: parent
                            text: grab.hovered || drag.active ? "≡" : song.index + 1
                            color: Theme.sub
                            font.pixelSize: Theme.smallSize
                            font.features: { "tnum": 1 }
                        }
                        HoverHandler { id: grab; cursorShape: Qt.SizeVerCursor }
                        DragHandler {
                            id: drag
                            target: null
                            onCentroidChanged: {
                                if (!active)
                                    return
                                const point = parent.mapToItem(list.contentItem, 1, centroid.position.y)
                                const to = list.indexAt(1, point.y)
                                if (to >= 0 && to !== song.index)
                                    view.playlist.moveTo(song.index, to)
                            }
                        }
                    }
                    Column {
                        Layout.fillWidth: true
                        Text {
                            width: parent.width
                            text: song.title
                            textFormat: Text.PlainText
                            color: song.playing ? Theme.accent : song.missing ? Theme.sub : Theme.ink
                            font.pixelSize: Theme.textSize
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            visible: text
                            text: song.missing ? qsTr("ファイルが見つかりません") : song.note || song.artist
                            textFormat: Text.PlainText
                            color: song.missing || song.job === 4 ? Theme.danger : Theme.sub
                            font.pixelSize: Theme.smallSize
                            elide: Text.ElideRight
                        }
                    }
                    // 変換の進み具合
                    Text {
                        visible: view.showJobs && song.job > 0
                        text: song.job === 2 ? Math.round(song.progress * 100) + "%"
                                             : ["", qsTr("待ち"), "", qsTr("済み"), qsTr("失敗"), qsTr("止めた")][song.job]
                        color: song.job === 4 ? Theme.danger : song.job === 2 ? Theme.ink : Theme.sub
                        font.pixelSize: Theme.smallSize
                        font.features: { "tnum": 1 }
                    }
                    // 揃える前の大きさと、動かす量
                    Text {
                        visible: view.playlist.align && list.width > 420 && song.lufs !== 0
                        text: view.lufs(song.lufs) + "　" + view.decibel(song.gain)
                        horizontalAlignment: Text.AlignRight
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        Layout.preferredWidth: 48
                        horizontalAlignment: Text.AlignRight
                        text: song.duration > 0 ? Theme.clock(song.duration) : ""
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        font.features: { "tnum": 1 }
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.line
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width * song.progress
                    height: 2
                    color: Theme.ink
                    visible: view.showJobs && song.job === 2
                }
            }

            Text {
                anchors.centerIn: parent
                width: Math.min(360, parent.width - 48)
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0
                text: qsTr("曲かフォルダを、ここに落とす")
                color: Theme.sub
                font.pixelSize: Theme.textSize
                wrapMode: Text.Wrap
            }
            DropArea {
                anchors.fill: parent
                onDropped: event => {
                    if (event.hasUrls)
                        view.playlist.add(event.urls)
                }
            }
        }

        // 音量揃えは、聴く時にも変換する時にも同じものが効く
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            spacing: 14

            CheckRow {
                text: qsTr("音量を揃える")
                checked: view.playlist.align
                onClicked: {
                    view.playlist.align = checked
                    checked = Qt.binding(() => view.playlist.align)
                }
            }
            Choice {
                visible: view.playlist.align
                implicitWidth: 170
                Accessible.name: qsTr("揃える先")
                options: [
                    { value: "average", label: qsTr("平均に") },
                    { value: "value", label: qsTr("決めた大きさに") },
                    { value: "track", label: qsTr("選んだ曲に") }
                ]
                current: view.playlist.alignTo
                onPicked: value => {
                    if (value === "track")
                        view.playlist.alignToSelected()
                    else
                        view.playlist.alignTo = value
                }
            }
            Field {
                visible: view.playlist.align && view.playlist.alignTo === "value"
                width: 72
                text: view.playlist.alignValue
                validator: DoubleValidator { bottom: -40; top: -5; decimals: 1 }
                Accessible.name: qsTr("揃える大きさ（LUFS）")
                onEditingFinished: {
                    view.playlist.alignValue = Number(text)
                    text = Qt.binding(() => view.playlist.alignValue)
                }
            }
            CheckRow {
                visible: view.playlist.align
                text: qsTr("アルバムの中の差は残す")
                checked: view.playlist.keepAlbums
                onClicked: {
                    view.playlist.keepAlbums = checked
                    checked = Qt.binding(() => view.playlist.keepAlbums)
                }
            }
            Text {
                visible: view.playlist.align
                height: Theme.target
                verticalAlignment: Text.AlignVCenter
                text: view.playlist.unmeasured > 0
                      ? qsTr("測っています。あと %1 曲").arg(view.playlist.unmeasured)
                      : view.playlist.lowered > 0
                        ? qsTr("%1 LUFS に揃えます（音割れを防ぐため %2 dB 下げています）")
                              .arg(view.playlist.target.toFixed(1)).arg(view.playlist.lowered.toFixed(1))
                        : view.playlist.count > 0 ? qsTr("%1 LUFS に揃えます").arg(view.playlist.target.toFixed(1)) : ""
                color: Theme.sub
                font.pixelSize: Theme.smallSize
            }
            Text {
                visible: view.playlist.align && view.session.levels.on
                height: Theme.target
                verticalAlignment: Text.AlignVCenter
                text: qsTr("再生には、設定の「ファイルごとの音量の差をなくす」が効いています")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
            }
            FlatButton {
                visible: !view.converting
                enabled: view.playlist.count > 0
                text: qsTr("まとめて変換")
                framed: true
                onClicked: view.converting = true
            }
            FlatButton {
                visible: !view.converting
                enabled: view.playlist.count > 0
                text: qsTr("曲をつなぐ")
                framed: true
                onClicked: view.joinAsked()
            }
        }
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            Layout.preferredHeight: Math.min(implicitHeight, view.height * 0.6)
            Layout.maximumHeight: implicitHeight
            active: view.converting
            visible: active
            sourceComponent: EncodePanel {
                playlist: view.playlist
                onClosed: view.converting = false
            }
        }
    }
    // 曲の行の右クリック。いくつか選んでいれば、外すのは選んだ曲全部
    Menu {
        id: rowMenu
        property int row: -1
        property string path: ""
        property bool missing: false
        function showFor(row: int, path: string, missing: bool) {
            rowMenu.row = row
            rowMenu.path = path
            rowMenu.missing = missing
            addMenu.paths = [path]
            addMenu.lists = view.session.playlists().filter(l => l.path !== view.playlist.file)
            popup()
        }
        MenuItem {
            text: qsTr("ここから鳴らす")
            enabled: !rowMenu.missing
            onTriggered: view.session.playRow(rowMenu.row)
        }
        MenuItem {
            text: qsTr("新しいタブで開く")
            enabled: !rowMenu.missing
            onTriggered: view.session.open(rowMenu.path, true)
        }
        MenuItem {
            text: qsTr("今のプレイリストに足す")
            enabled: !rowMenu.missing
            onTriggered: view.session.addToList([rowMenu.path])
        }
        AddToListMenu {
            id: addMenu
            session: view.session
        }
        MenuItem {
            text: qsTr("入っているフォルダを開く")
            enabled: rowMenu.path.startsWith("/") && !rowMenu.missing
            onTriggered: Qt.openUrlExternally("file://" + rowMenu.path.slice(0, rowMenu.path.lastIndexOf("/") + 1).split("/").map(encodeURIComponent).join("/"))
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("見つからない曲を探す")
            enabled: view.playlist.missingCount > 0
            onTriggered: view.findMissing()
        }
        MenuItem {
            text: view.playlist.selectedCount > 1 ? qsTr("選んだ %1 曲を外す").arg(view.playlist.selectedCount) : qsTr("外す")
            onTriggered: view.playlist.removeSelected()
        }
    }
}
