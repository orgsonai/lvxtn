pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 今の曲のジャケットと歌詞。横に広ければ左右に、細ければ上下に並べる
Rectangle {
    id: view

    required property var song       // SongDetails
    required property MpvPlayer player
    property string title: ""
    signal makeAsked // 歌詞に時刻を付けたい
    signal editAsked // 曲を編集したい
    signal input(string name) // 歌詞の余白を押した
    property bool large: false       // 画面いっぱいに出す時。文字を大きくする
    property bool over: false        // エフェクトの上に重ねる。歌詞は真ん中、曲の名前は左下
    property real covered: 0         // 重ねる時、右の欄に隠れる幅
    property bool words: true        // 歌詞を出す
    property real early: 0           // 歌詞を早めに出す秒
    property bool awake: false       // 重ねる時の曲の名前は、マウスを動かしている間と、曲の頭だけ
    property string artist: ""
    readonly property color ink: over ? "#f5f5f5" : Theme.ink // 映像の地は、明るい見た目の時も暗い
    readonly property color sub: over ? "#b8b8b8" : Theme.sub
    readonly property bool named: awake || fresh.running
    onTitleChanged: fresh.restart()
    Timer { id: fresh; interval: 6000 }
    readonly property bool side: width >= 640
    readonly property bool hasLyrics: song.lines.length > 0
    readonly property bool hasCover: String(song.cover) !== ""
    readonly property int now: song.timed && player ? song.lineAt(player.position + early) : -1

    color: !over ? Theme.ground : view.words && hasLyrics ? Qt.rgba(0, 0, 0, 0.42) : "transparent"

    // 下の画面へ通さない
    MouseArea {
        anchors.fill: parent
        visible: !view.large
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    Image {
        id: cover
        visible: view.hasCover && !view.over
        x: 24
        y: view.side ? (parent.height - height) / 2 : 24
        width: !visible ? 0 : view.side ? Math.min(parent.width * 0.42, parent.height - 48) - 24
                                        : Math.min(parent.width - 48, parent.height * 0.4)
        height: width
        source: view.song.cover
        sourceSize: Qt.size(1024, 1024)
        asynchronous: true
        autoTransform: true
        retainWhileLoading: true
        fillMode: Image.PreserveAspectFit
        horizontalAlignment: view.hasLyrics && !view.side ? Image.AlignLeft : Image.AlignHCenter
        verticalAlignment: view.side ? Image.AlignVCenter : Image.AlignTop
        mipmap: true
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("ジャケット")
    }

    // 重ねる時の、曲の名前
    Row {
        id: badge
        x: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        z: 1
        spacing: 14
        visible: opacity > 0
        opacity: view.over && view.named ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fade * 3 } }
        Image {
            width: visible ? 72 : 0
            height: 72
            visible: view.hasCover
            source: view.over ? view.song.cover : ""
            sourceSize: Qt.size(288, 288)
            asynchronous: true
            autoTransform: true
            retainWhileLoading: true
            fillMode: Image.PreserveAspectCrop
            mipmap: true
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, view.width - view.covered - 48 - (view.hasCover ? 86 : 0))
            Text {
                width: parent.width
                text: view.title
                textFormat: Text.PlainText
                color: view.ink
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.5)
                font.pixelSize: Theme.titleSize
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: text !== ""
                text: view.artist
                textFormat: Text.PlainText
                color: view.sub
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.5)
                font.pixelSize: Theme.textSize
                elide: Text.ElideRight
            }
        }
    }

    Item {
        id: words
        anchors.fill: parent
        anchors.leftMargin: view.over ? Math.max(24, (parent.width - view.covered - 900) / 2) : view.hasCover && view.side ? cover.x + cover.width + 32 : 24
        anchors.topMargin: view.hasCover && !view.side && !view.over ? cover.y + cover.height + 16 : 24
        anchors.rightMargin: view.over ? anchors.leftMargin + view.covered : 8
        anchors.bottomMargin: view.over ? 120 : 8

        Text {
            id: heading
            width: parent.width - 16 - make.width
            visible: !view.over
            text: view.title
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: view.large ? Theme.titleSize : Theme.textSize
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        FlatButton {
            id: make
            anchors.right: parent.right
            anchors.rightMargin: 8
            y: (heading.font.pixelSize * 1.4 - height) / 2
            visible: view.title !== "" && (!view.over || view.awake)
            text: view.song.timed ? qsTr("時刻を直す") : qsTr("歌詞を作る")
            onClicked: view.makeAsked()
        }
        FlatButton {
            id: cutting
            anchors.right: make.left
            y: make.y
            visible: make.visible
            text: qsTr("曲を編集")
            onClicked: view.editAsked()
        }
        Text {
            anchors.top: heading.bottom
            anchors.topMargin: 12
            width: parent.width - 16
            visible: !view.hasLyrics && view.words && !view.song.loading && !view.over
            text: qsTr("歌詞はありません。曲と同じ名前の .lrc か .txt を、同じフォルダに置くと出ます。")
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }

        ListView {
            id: list
            anchors.top: view.over ? parent.top : heading.bottom
            anchors.topMargin: view.over ? 0 : 12
            // 重ねる時は、最初と最後の行も真ん中に来るように、前後をあける
            topMargin: view.over ? height * 0.45 : 0
            bottomMargin: topMargin
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            visible: view.hasLyrics && view.words
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.song.lines
            ScrollBar.vertical: ScrollBar {}

            // 今の行を真ん中へ。自分で動かした後は、しばらくそのままにする
            function follow() {
                if (view.now < 0 || browsing.running || moving)
                    return
                glide.stop()
                const from = contentY
                positionViewAtIndex(view.now, ListView.Center)
                if (!view.over || !visible)
                    return
                glide.from = from
                glide.to = contentY
                glide.start()
            }
            NumberAnimation on contentY {
                id: glide
                running: false
                duration: 450
                easing.type: Easing.InOutCubic
            }
            onMovementStarted: {
                glide.stop()
                browsing.restart()
            }
            onMovementEnded: browsing.restart()
            // 行と余白が並び終えてから合わせる
            onHeightChanged: Qt.callLater(follow)
            onTopMarginChanged: Qt.callLater(follow)
            onModelChanged: {
                browsing.stop()
                glide.stop()
                positionViewAtBeginning()
                Qt.callLater(follow)
            }
            Connections {
                target: view
                function onNowChanged() { list.follow() }
            }
            // 画面いっぱいの時の余白は、絵の上を押したのと同じ。1 回目はすぐ効かせ、2 回続いたら元に戻して全画面にする
            TapHandler {
                enabled: view.large
                property double before: 0
                onTapped: point => {
                    const at = list.mapToItem(list.contentItem, point.position)
                    const line = list.itemAt(at.x, at.y)
                    if (line && line.holds(at.x, at.y - line.y))
                        return
                    const twice = Date.now() - before < Application.styleHints.mouseDoubleClickInterval
                    before = twice ? 0 : Date.now()
                    view.input("MouseLeft")
                    if (twice)
                        view.input("MouseLeftDouble")
                }
            }
            Timer {
                id: browsing
                interval: 4000
                onTriggered: list.follow()
            }

            delegate: Item {
                id: line
                required property int index
                required property string modelData
                readonly property bool here: index === view.now
                readonly property bool sings: here && view.song.karaoke(index)

                // 押すとそこへ飛ぶのは、画面いっぱいの時は字の上だけ
                function holds(x: real, y: real): bool {
                    const left = view.over ? (words.width - words.contentWidth) / 2 : 0
                    return modelData !== "" && view.song.timed && (!view.large || (x > left - 12 && x < left + words.contentWidth + 12))
                }
                width: list.width
                height: words.implicitHeight + (view.large ? 14 : 10)
                Accessible.role: Accessible.StaticText
                Accessible.name: modelData

                Text {
                    id: words
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 16
                    textFormat: line.sings ? Text.StyledText : Text.PlainText
                    text: line.sings ? view.song.colored(line.index, view.player.position + view.early, Theme.accent, view.ink)
                                     : line.modelData || " "
                    color: !view.song.timed || line.here || (hover.hovered && line.holds(hover.point.position.x, 0)) ? view.ink : view.sub
                    horizontalAlignment: view.over ? Text.AlignHCenter : Text.AlignLeft
                    style: view.over ? Text.Outline : Text.Normal
                    styleColor: Qt.rgba(0, 0, 0, 0.45)
                    font.pixelSize: view.over ? Math.round(Theme.textSize * 1.6) : view.large ? Math.round(Theme.textSize * 1.3) : Theme.textSize
                    font.weight: line.here ? Font.Medium : Font.Normal
                    wrapMode: Text.Wrap
                }
                HoverHandler {
                    id: hover
                    enabled: view.song.timed
                    cursorShape: line.holds(point.position.x, 0) ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
                TapHandler {
                    enabled: view.song.timed
                    onTapped: point => {
                        if (!line.holds(point.position.x, point.position.y))
                            return
                        browsing.stop()
                        view.player.seekTo(view.song.startOf(line.index))
                    }
                }
            }
        }
    }
}
