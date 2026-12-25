pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 今の動画の区切り。押すとその頭へ飛ぶ。直した分は動画のファイルに書かず、アプリの側で覚える
Rectangle {
    id: panel

    required property MpvPlayer player
    required property var view // VideoView
    required property var book // SectionBook
    readonly property bool editable: player !== null && player.loaded && !player.disc
    readonly property string origin: player?.sectionOrigin ?? ""
    readonly property var progress: view ? book.searching[view.path] : undefined // 調べていなければ undefined
    signal picked(int index)
    signal addAsked
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal closed

    function rename(start: real, title: string) {
        const index = player?.sections.findIndex(s => s.start === start) ?? -1
        if (index >= 0)
            player.renameSection(index, title)
    }

    implicitHeight: head.height + (list.count > 0 ? list.contentHeight : Theme.row) + foot.height + 25
    color: Theme.surface

    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle { width: parent.width; height: 1; color: Theme.line }
    Rectangle { width: 1; height: parent.height; color: Theme.line }

    Item {
        id: head
        x: 16
        y: 12
        width: parent.width - 28
        height: Theme.target
        Grip { placer: panel.placer }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("区切り")
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
        FlatButton {
            anchors.right: parent.right
            text: qsTr("閉じる")
            glyph: "M7 7l10 10M17 7L7 17"
            onClicked: panel.closed()
        }
    }

    Text {
        x: 16
        anchors.top: head.bottom
        width: parent.width - 32
        height: Theme.row
        visible: list.count === 0
        text: qsTr("この動画には区切りがありません。")
        color: Theme.sub
        font.pixelSize: Theme.textSize
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        anchors.top: head.bottom
        anchors.bottom: foot.top
        x: 1
        width: parent.width - 1
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: panel.player?.sections ?? []
        ScrollBar.vertical: ScrollBar {}

        // 自分で一覧を動かしている間は、引き戻さない
        readonly property int now: panel.player?.section ?? -1
        function follow() {
            if (now >= 0 && now < count && !over.hovered)
                positionViewAtIndex(now, ListView.Contain)
        }
        onNowChanged: follow()
        onModelChanged: {
            finish(true) // 名前を打っている間に、ほかの区切りを直した
            Qt.callLater(follow)
        }
        property int renaming: -1
        // 打ちかけの名前。並びが変わっても迷わないよう、番号ではなく時刻で覚える
        property var draft: null
        function finish(save: bool) {
            if (save && draft)
                Qt.callLater(panel.rename, draft.start, draft.title)
            draft = null
            renaming = -1
        }
        onVisibleChanged: follow()
        HoverHandler { id: over }

        delegate: AbstractButton {
            id: row
            required property int index
            required property var modelData
            readonly property bool here: index === list.now

            width: list.width
            height: Theme.row
            focusPolicy: Qt.TabFocus
            hoverEnabled: true
            text: modelData.title
            Accessible.name: Theme.clock(modelData.start) + " " + text
            onClicked: panel.picked(index)
            onActiveFocusChanged: {
                if (activeFocus)
                    list.positionViewAtIndex(index, ListView.Contain)
            }

            background: Rectangle {
                color: row.down ? Theme.line : row.hovered ? Theme.raised : "transparent"
                border.width: row.visualFocus ? 2 : 0
                border.color: Theme.accent
                Rectangle {
                    width: 2
                    height: parent.height
                    visible: row.here
                    color: Theme.accent
                }
            }
            readonly property bool editing: list.renaming === index
            readonly property bool tools: panel.editable && !editing
                && (hovered || activeFocus || rename.activeFocus || remove.activeFocus)
            contentItem: Item {
                Text {
                    id: time
                    x: 15
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(64 * Theme.scale)
                    text: Theme.clock(row.modelData.start)
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                    font.features: { "tnum": 1 }
                }
                Text {
                    anchors.left: time.right
                    anchors.right: row.tools ? edit.left : parent.right
                    anchors.rightMargin: row.tools ? 4 : 16
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !row.editing
                    text: row.text
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                    elide: Text.ElideRight
                }
                Row {
                    id: edit
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.tools
                    FlatButton {
                        id: rename
                        text: qsTr("名前を変える")
                        glyph: "M5 19l1-4L16.5 4.5l3 3L9 18zM14 7l3 3"
                        onClicked: {
                            name.text = row.modelData.named ? row.modelData.title : ""
                            list.renaming = row.index
                            name.forceActiveFocus()
                            name.selectAll()
                        }
                    }
                    FlatButton {
                        id: remove
                        text: qsTr("この区切りを消す")
                        glyph: "M5 7h14M10 7V4.5h4V7M7 7l1 12.5h8L17 7"
                        onClicked: panel.player.removeSection(row.index)
                    }
                }
                Field {
                    id: name
                    onTextEdited: list.draft = { start: row.modelData.start, title: text }
                    anchors.left: time.right
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.editing
                    placeholderText: qsTr("区切り %1").arg(row.index + 1)
                    Accessible.name: qsTr("区切りの名前")
                    Keys.onEscapePressed: {
                        list.finish(false)
                        row.forceActiveFocus()
                    }
                    onAccepted: {
                        list.finish(true)
                        row.forceActiveFocus()
                    }
                    onActiveFocusChanged: {
                        if (!activeFocus && row.editing && Window.active)
                            list.finish(true)
                    }
                }
            }
        }
    }

    Column {
        id: foot
        anchors.bottom: parent.bottom
        anchors.bottomMargin: panel.editable ? 8 : 12
        x: 6
        width: parent.width - 12
        visible: panel.editable
        height: visible ? implicitHeight : 0

        Flow {
            width: parent.width
            FlatButton {
                text: qsTr("今の位置に足す")
                onClicked: panel.addAsked()
            }
            FlatButton {
                visible: panel.origin === "" && panel.progress === undefined
                text: qsTr("自動で探す")
                onClicked: panel.view.searchSections()
            }
            FlatButton {
                visible: panel.progress !== undefined
                text: qsTr("探すのをやめる（%1%）").arg(Math.floor((panel.progress ?? 0) * 100))
                onClicked: panel.book.cancel(panel.view.path)
            }
            // 直した分は戻せないので、2 回押してもらう
            FlatButton {
                id: undo
                property bool sure: false
                visible: panel.origin === "own"
                onVisibleChanged: sure = false
                onActiveFocusChanged: sure = false
                text: sure ? qsTr("もう一度押すと、直した分が消えます") : qsTr("直す前に戻す")
                onClicked: {
                    if (sure) {
                        panel.book.forget(panel.view.path)
                        panel.view.readSections()
                    }
                    sure = !sure
                }
            }
        }
        Text {
            x: 10
            width: parent.width - 20
            visible: panel.origin === "found"
            text: qsTr("暗転・無音・場面の切り替わりから見つけたものです。違う所もあります。")
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
    }
}
