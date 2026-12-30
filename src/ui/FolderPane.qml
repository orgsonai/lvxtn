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
    readonly property bool pictures: session.preferences.values["list.pictures"] // 絵だけを並べる
    // 動画の絵の頼み方。away = ネットワーク上なので控えめに作る、kept = 前に作ったものだけ出す
    readonly property string videoWay: !session.folder.away ? "here/" : session.preferences.values["net.pictures"] ? "away/" : "kept/"
    signal done // 画面へ戻る
    signal entered // フォルダへ入った。まだ選んでいる途中なので、一覧は出したまま
    signal run(string action)
    function askPlace() { places.begin() }
    signal searchAsked // 登録した曲から探したい
    // 中のフォルダも探す。もう一度で、やめる
    function dig(on: bool) {
        session.folder.deep = on
        filter.forceActiveFocus()
        filter.selectAll()
    }
    signal picked(bool listing) // プレイリストへ切り替えたい

    // 選んでいるもの（12-31 ユーザー指定）。クリックで開いたもの 1 つ、Ctrl+クリックで 1 つずつ足し引き、
    // Shift+クリックで範囲。開いたものが替わると、選ぶのもそれに付いて行く
    property var chosen: ({}) // 場所 → { kind, url }
    property string anchor: "" // Shift+クリックの起点
    readonly property int chosenCount: Object.keys(chosen).length
    function choose(path: string, kind: string, url: url, how: int) {
        const next = how & Qt.ControlModifier ? Object.assign({}, chosen) : {}
        if (how & Qt.ShiftModifier && anchor !== "" && list.find(anchor) >= 0) {
            const from = list.find(anchor)
            const to = list.find(path)
            for (let i = Math.min(from, to); i <= Math.max(from, to); ++i) {
                const item = list.entryAt(i)
                next[item.path] = { kind: item.kind, url: item.url }
            }
        } else {
            if (how & Qt.ControlModifier && next[path] !== undefined)
                delete next[path]
            else
                next[path] = { kind: kind, url: url }
            anchor = path
        }
        chosen = next
    }
    function chooseOnly(path: string, kind: string, url: url) {
        if (chosen[path] === undefined)
            choose(path, kind, url, 0)
    }
    function chosenPaths(): var { return Object.keys(chosen) }
    // プレイリストに入るもの（動画・曲・フォルダ・プレイリスト）だけ
    function chosenSongs(): var {
        return Object.keys(chosen).filter(p => ["audio", "video", "folder", "playlist"].includes(chosen[p].kind))
    }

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
                text: qsTr("中のフォルダも探す")
                on: pane.session.folder.deep
                enabled: !pane.session.folder.packed
                Accessible.role: Accessible.CheckBox
                Accessible.checked: on
                glyph: "M10.5 4.5a6 6 0 1 1 0 12 6 6 0 0 1 0-12M15 15l5 5"
                onClicked: pane.dig(!pane.session.folder.deep)
            }
        }
        PlaceBox {
            id: places
            Layout.fillWidth: true
            session: pane.session
            onDone: pane.done()
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 6
            Layout.bottomMargin: 8
            spacing: 6
            Field {
                id: filter
                Layout.fillWidth: true
                placeholderText: pane.session.folder.deep ? qsTr("中のフォルダも探す") : qsTr("絞り込み")
                Accessible.name: placeholderText
                text: pane.session.folder.filter
                onTextEdited: pane.session.folder.filter = text
                Keys.onEscapePressed: {
                    pane.session.folder.filter = ""
                    pane.done()
                }
            }
            FlatButton {
                text: qsTr("並び順")
                glyph: "M4 7h9M4 12h7M4 17h5M17 6v12M14 15l3 3 3-3"
                on: pane.session.preferences.values["list.sort"] !== "name"
                enabled: !pane.session.folder.packed
                onClicked: sortMenu.popup()
            }
            FlatButton {
                text: qsTr("絵だけにする")
                glyph: "M4 5h7v6H4zM13 5h7v6h-7zM4 13h7v6H4zM13 13h7v6h-7z"
                on: pane.pictures
                Accessible.role: Accessible.CheckBox
                Accessible.checked: on
                onClicked: pane.run("list.pictures")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 6
            Layout.bottomMargin: 4
            visible: pane.session.folder.deep
            spacing: 0
            Note {
                Layout.fillWidth: true
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                text: pane.session.folder.filter.trim() === "" ? ""
                    : pane.session.folder.searching ? qsTr("探しています　%1 件").arg(list.count)
                    : pane.session.folder.full ? qsTr("%1 件で止めました").arg(list.count) : qsTr("%1 件").arg(list.count)
            }
            FlatButton {
                text: qsTr("登録した曲から探す")
                onClicked: pane.searchAsked()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }

        // 名前も出す時は 1 列、絵だけの時は幅に入るだけ横に並べる
        GridView {
            id: list
            readonly property int columns: pane.pictures ? Math.max(1, Math.floor((width - Theme.listBar) / (120 * Theme.scale))) : 1
            cellWidth: Math.max(1, Math.floor((width - (pane.pictures ? Theme.listBar : 0)) / columns))
            cellHeight: pane.pictures ? Math.max(1, Math.round(cellWidth * 0.75)) : Theme.row
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: pane.session.folder
            ScrollBar.vertical: ListBar { id: bar }

            function showCurrent() {
                forceLayout() // 並べ方を変えた直後は、前の大きさのまま送ってしまう
                const row = find(pane.session.path)
                if (row >= 0)
                    positionViewAtIndex(row, GridView.Contain)
            }
            onColumnsChanged: Qt.callLater(showCurrent)
            Connections {
                target: pane
                function onPicturesChanged() { Qt.callLater(list.showCurrent) }
            }
            // フォルダごとに、見ていた所を覚えて、戻った時にそこを出す
            property var spots: ({})
            property string here: "" // 今のフォルダ。自分で書き替える（結び付けると、覚える前に次の名前になる）
            Component.onCompleted: {
                here = pane.session.folder.path
                Qt.callLater(settle)
            }
            property string cameFrom: "" // 今のフォルダの前にいた所
            property bool moved: true // 移った後、まだ場所を決めていない
            property string seen: "" // 最後に場所を合わせたファイル
            function pathAt(row: int): string { return model.data(model.index(row, 0), Qt.UserRole + 2) ?? "" }
            function entryAt(row: int): var { // FolderModel の Role の順（path・url・kind）
                const at = model.index(row, 0)
                return { path: model.data(at, Qt.UserRole + 2), url: model.data(at, Qt.UserRole + 3), kind: model.data(at, Qt.UserRole + 4) }
            }
            function find(path: string): int {
                for (let i = 0; i < count; ++i) {
                    if (pathAt(i) === path)
                        return i
                }
                return -1
            }
            function remember() {
                const top = indexAt(1, contentY)
                const item = top < 0 ? null : itemAtIndex(top)
                if (item && !moved)
                    spots[here] = { path: pathAt(top), by: contentY - item.y, y: contentY - originY, file: seen }
            }
            function settle() {
                const file = pane.session.path
                const fresh = file !== seen
                if (moved) {
                    if (count === 0)
                        return // ネットワークの返事を待っている
                    moved = false
                    seen = file
                    forceLayout()
                    const spot = spots[here]
                    const child = spot ? -1 : find(cameFrom)
                    if (spot) {
                        const row = find(spot.path)
                        if (row >= 0)
                            positionViewAtIndex(row, GridView.Beginning)
                        const y = row >= 0 ? contentY + spot.by : originY + spot.y
                        contentY = Math.max(originY, Math.min(originY + contentHeight - height, y))
                    } else if (child >= 0) {
                        positionViewAtIndex(child, GridView.Center) // 出て来たフォルダが見えるように
                    }
                    // 別のファイルを開いて移って来た時だけ、それが見える所まで動かす
                    if (spot ? fresh && file !== spot.file : child < 0 || fresh)
                        showCurrent()
                } else if (fresh) {
                    seen = file
                    showCurrent()
                }
                // 開いたものが替わったら、選ぶのもそれにする
                if (file !== followed) {
                    followed = file
                    const row = find(file)
                    if (row >= 0) {
                        const item = entryAt(row)
                        pane.chosen = { [item.path]: { kind: item.kind, url: item.url } }
                        pane.anchor = item.path
                    }
                }
            }
            property string followed: ""
            Connections {
                target: pane.session
                function onStageChanged() { Qt.callLater(list.settle) }
            }
            Connections {
                target: pane.session.folder
                function onPathChanged() { // 中身が入れ替わる前に来る
                    bar.halt()
                    list.cancelFlick()
                    list.remember()
                    list.cameFrom = list.here
                    list.here = pane.session.folder.path
                    list.moved = true
                    pane.chosen = {}
                    pane.anchor = ""
                    Qt.callLater(list.settle)
                }
                function onModelReset() {
                    if (list.moved)
                        Qt.callLater(list.settle)
                }
            }

            delegate: Rectangle {
                id: row

                required property string name
                required property string path
                required property url url
                required property string kind
                required property double stamp
                required property string where
                readonly property bool sounding: path === pane.session.musicPath && pane.session.hasMusic

                readonly property bool here: pane.chosen[path] !== undefined // 選んでいる
                readonly property bool showing: path === pane.session.path // 今のタブに出ている。選んでいなくても緑で分かる
                // 絵の無いもの（フォルダ・曲・絵を作れなかったもの）は、絵だけの時も名前で見分ける
                readonly property bool named: !pane.pictures || small.status === Image.Null || small.status === Image.Error

                width: list.cellWidth
                height: list.cellHeight
                color: here ? Theme.chosen : hover.hovered ? Theme.ground : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: name

                ToolTip.visible: !named && hover.hovered && !carry.active
                ToolTip.delay: 600
                ToolTip.text: where ? where + "/" + name : name

                HoverHandler { id: hover }
                // 引いて、プレイリストや並べた画面へ落とせる。ZIP・CBZ の中のものは、ファイルではないので引けない
                Drag.active: carry.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction
                Drag.mimeData: { "text/uri-list": (row.here ? pane.chosenPaths().map(p => String(pane.chosen[p].url)) : [String(row.url)]).join("\r\n") + "\r\n" }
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
                    const folder = kind === "folder" // 開くと、この行は無くなる
                    pane.session.open(path, newTab)
                    if (folder)
                        pane.entered()
                    else
                        pane.done()
                }
                // 押すと開く。Ctrl で 1 つずつ、Shift で範囲を選ぶ。中クリックは、いつも新しいタブで開く
                TapHandler {
                    acceptedModifiers: Qt.NoModifier
                    onTapped: {
                        pane.choose(row.path, row.kind, row.url, Qt.NoModifier)
                        row.openIn(row.fresh)
                    }
                }
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: pane.choose(row.path, row.kind, row.url, Qt.ControlModifier)
                }
                TapHandler {
                    acceptedModifiers: Qt.ShiftModifier
                    onTapped: pane.choose(row.path, row.kind, row.url, Qt.ShiftModifier)
                }
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier | Qt.ShiftModifier
                    onTapped: pane.choose(row.path, row.kind, row.url, Qt.ControlModifier | Qt.ShiftModifier)
                }
                TapHandler {
                    acceptedButtons: Qt.MiddleButton
                    onTapped: row.openIn(true)
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: {
                        pane.chooseOnly(row.path, row.kind, row.url) // 選んでいないものを押したら、それだけにする
                        rowMenu.showFor(row.path, row.kind)
                    }
                }

                Image {
                    id: small
                    x: pane.pictures ? 4 : 12
                    width: pane.pictures ? parent.width - 8 : 44
                    height: pane.pictures ? parent.height - 8 : 32
                    anchors.verticalCenter: parent.verticalCenter
                    source: row.kind === "image" && pane.session.folder.packed ? "image://inside/" + encodeURIComponent(row.path)
                            : row.kind === "image" ? row.url + "#" + row.stamp // 中身が替わったら読み直す
                            : row.kind === "video" ? "image://video/" + pane.videoWay + encodeURIComponent(row.path) : ""
                    sourceSize.width: pane.pictures ? 320 : 88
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
                    x: pane.pictures ? Math.round((parent.width - width) / 2) : 22
                    y: Math.round((parent.height - height - (pane.pictures && row.named ? label.height : 0)) / 2)
                    visible: small.status !== Image.Ready
                    kind: row.kind
                    ink: row.sounding || row.showing ? Theme.accent : Theme.sub
                }
                Text {
                    id: label
                    x: pane.pictures ? 8 : 66
                    y: pane.pictures ? parent.height - height - 6 : 0
                    width: parent.width - x - (pane.pictures ? 8 : Theme.listBar + 4)
                    height: pane.pictures ? Math.round(Theme.smallSize * 3.2) : row.where ? Math.round(parent.height * 0.58) : parent.height // 2 行ぶん
                    visible: row.named
                    horizontalAlignment: pane.pictures ? Text.AlignHCenter : Text.AlignLeft
                    verticalAlignment: pane.pictures ? Text.AlignTop : Text.AlignVCenter
                    wrapMode: pane.pictures ? Text.Wrap : Text.NoWrap
                    maximumLineCount: pane.pictures ? 2 : 1
                    text: row.name
                    textFormat: Text.PlainText
                    color: row.sounding || row.showing ? Theme.accent : Theme.ink
                    font.pixelSize: pane.pictures ? Theme.smallSize : Theme.textSize
                    elide: pane.pictures ? Text.ElideRight : Theme.cut // 2 行の時は、後ろしか省けない
                }
                Text { // 探した時の、置いてある所
                    x: label.x
                    y: label.height
                    width: label.width
                    height: parent.height - y
                    visible: !pane.pictures && row.where !== ""
                    text: row.where
                    textFormat: Text.PlainText
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                    elide: Text.ElideMiddle
                }
                // 絵で地が隠れるので、枠で囲む
                Rectangle {
                    anchors.fill: parent
                    visible: pane.pictures && (row.here || row.showing)
                    color: "transparent"
                    border.width: 3
                    border.color: row.showing ? Theme.accent : Theme.ink // 選んだだけのものは白い枠
                }
            }

            Text {
                anchors.centerIn: parent
                visible: list.count === 0
                text: pane.session.folder.searching ? qsTr("探しています") : pane.session.folder.loading ? qsTr("読み込んでいます") : pane.session.folder.filter ? qsTr("見つかりません") : qsTr("開けるものがありません")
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
        id: sortMenu
        Repeater {
            model: pane.session.preferences.items.find(i => i.key === "list.sort")?.options ?? []
            delegate: MenuItem {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: pane.session.preferences.values["list.sort"] === modelData.value
                onTriggered: pane.session.preferences.set("list.sort", modelData.value)
            }
        }
    }
    Menu {
        id: rowMenu

        property string path: ""
        property bool addable: false

        property var paths: [] // 選んでいるもの全部
        function showFor(path, kind) {
            rowMenu.path = path
            paths = pane.chosenPaths()
            const songs = pane.chosenSongs()
            addable = songs.length > 0
            addMenu.paths = songs
            addMenu.lists = pane.session.playlists().filter(l => l.path !== path)
            popup()
        }

        MenuItem {
            text: rowMenu.paths.length > 1 ? qsTr("%1 個を新しいタブで開く").arg(rowMenu.paths.length) : qsTr("新しいタブで開く")
            onTriggered: {
                for (const path of rowMenu.paths)
                    pane.session.open(path, true)
            }
        }
        MenuItem {
            text: qsTr("今のプレイリストに足す")
            enabled: rowMenu.addable
            onTriggered: pane.session.addToList(addMenu.paths)
        }
        AddToListMenu {
            id: addMenu
            session: pane.session
            enabled: rowMenu.addable
        }
        MenuItem {
            text: qsTr("入っているフォルダを開く")
            enabled: rowMenu.path.startsWith("/") && !pane.session.folder.packed
            onTriggered: Qt.openUrlExternally("file://" + rowMenu.path.slice(0, rowMenu.path.lastIndexOf("/") + 1).split("/").map(encodeURIComponent).join("/"))
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
