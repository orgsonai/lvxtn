import QtQuick
import QtQuick.Layouts
import Lvxtn

// 今鳴っているものの操作。画面がどう変わっても、いつもこの 1 本。
// 再生位置は帯の上端いっぱいに引き、窓が細くても一番長く取る
Rectangle {
    id: bar

    required property MpvPlayer player
    property bool fullscreen: false
    readonly property bool playing: player.loaded && !player.paused && !player.ended

    signal run(string action)

    implicitHeight: Theme.bar
    color: Theme.surface

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: 6
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: Theme.gap

        FlatButton {
            text: bar.playing ? qsTr("一時停止") : qsTr("再生")
            glyph: bar.playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z"
            glyphFilled: true
            enabled: bar.player.loaded
            onClicked: bar.run("play.toggle")
        }
        Text {
            visible: bar.player.loaded
            text: bar.player.discMenu ? qsTr("メニュー")
                                      : Theme.clock(bar.player.position) + " / " + Theme.clock(bar.player.duration)
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            font.features: { "tnum": 1 }
        }
        Text {
            Layout.fillWidth: true
            opacity: width > 60 ? 1 : 0 // 「…」だけになるなら出さない
            text: bar.player.name
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.textSize
            elide: Text.ElideMiddle
        }
        FlatButton {
            visible: bar.player.disc && !bar.player.discMenu
            text: qsTr("ディスクのメニュー")
            onClicked: bar.run("video.discMenu")
        }
        SeekBar {
            Layout.preferredWidth: 88
            visible: bar.width > 520
            to: 100
            current: bar.player.volume
            fill: Theme.sub
            Accessible.name: qsTr("音量")
            onMoved: bar.player.volume = value
        }
        FlatButton {
            text: bar.fullscreen ? qsTr("全画面をやめる") : qsTr("全画面")
            glyph: bar.fullscreen ? "M9 4v5H4M15 4v5h5M9 20v-5H4M15 20v-5h5" : "M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"
            onClicked: bar.run("window.fullscreen")
        }
    }

    SeekBar {
        width: parent.width
        y: -height / 2
        implicitHeight: 20
        enabled: bar.player.loaded && bar.player.duration > 0 && !bar.player.discMenu
        to: Math.max(1, bar.player.duration)
        current: bar.player.discMenu ? 0 : bar.player.position
        Accessible.name: qsTr("再生位置")
        onMoved: bar.player.seekTo(value)
    }
}
