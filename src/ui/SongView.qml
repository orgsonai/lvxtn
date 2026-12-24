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
    property bool large: false       // 画面いっぱいに出す時。文字を大きくする
    readonly property bool side: width >= 640
    readonly property bool hasLyrics: song.lines.length > 0
    readonly property bool hasCover: String(song.cover) !== ""
    readonly property int now: song.timed && player ? song.lineAt(player.position) : -1

    color: Theme.ground

    // 下の画面へ通さない
    MouseArea {
        anchors.fill: parent
        visible: !view.large
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    Image {
        id: cover
        visible: view.hasCover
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

    Item {
        id: words
        anchors.fill: parent
        anchors.leftMargin: view.hasCover && view.side ? cover.x + cover.width + 32 : 24
        anchors.topMargin: view.hasCover && !view.side ? cover.y + cover.height + 16 : 24
        anchors.rightMargin: 8
        anchors.bottomMargin: 8

        Text {
            id: heading
            width: parent.width - 16 - make.width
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
            visible: view.title !== ""
            text: view.song.timed ? qsTr("時刻を直す") : qsTr("歌詞を作る")
            onClicked: view.makeAsked()
        }
        Text {
            anchors.top: heading.bottom
            anchors.topMargin: 12
            width: parent.width - 16
            visible: !view.hasLyrics && !view.song.loading
            text: qsTr("歌詞はありません。曲と同じ名前の .lrc か .txt を、同じフォルダに置くと出ます。")
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }

        ListView {
            id: list
            anchors.top: heading.bottom
            anchors.topMargin: 12
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            visible: view.hasLyrics
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.song.lines
            ScrollBar.vertical: ScrollBar {}

            // 今の行を真ん中へ。自分で動かした後は、しばらくそのままにする
            function follow() {
                if (view.now >= 0 && !browsing.running && !moving)
                    positionViewAtIndex(view.now, ListView.Center)
            }
            onMovementStarted: browsing.restart()
            onMovementEnded: browsing.restart()
            onHeightChanged: follow()
            onModelChanged: {
                browsing.stop()
                positionViewAtBeginning()
            }
            Connections {
                target: view
                function onNowChanged() { list.follow() }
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

                width: list.width
                height: words.implicitHeight + (view.large ? 14 : 10)
                Accessible.role: Accessible.StaticText
                Accessible.name: modelData

                Text {
                    id: words
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 16
                    textFormat: line.sings ? Text.StyledText : Text.PlainText
                    text: line.sings ? view.song.colored(line.index, view.player.position, Theme.accent, Theme.ink)
                                     : line.modelData || " "
                    color: !view.song.timed || line.here || hover.hovered ? Theme.ink : Theme.sub
                    font.pixelSize: view.large ? Math.round(Theme.textSize * 1.3) : Theme.textSize
                    font.weight: line.here ? Font.Medium : Font.Normal
                    wrapMode: Text.Wrap
                }
                HoverHandler {
                    id: hover
                    enabled: view.song.timed
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    enabled: view.song.timed
                    onTapped: {
                        browsing.stop()
                        view.player.seekTo(view.song.startOf(line.index))
                    }
                }
            }
        }
    }
}
