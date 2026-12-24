pragma ComponentBehavior: Bound

import QtQuick
import Lvxtn

// 動画 1 本分の画面と再生。動画を開いたタブごとに 1 つ作られる
Item {
    id: view

    required property var session
    required property int tabId
    property real volume: 100
    property bool hardware: true
    onHardwareChanged: movie.setHardware(hardware)
    Component.onCompleted: movie.setHardware(hardware)
    readonly property alias player: movie

    MpvPlayer {
        id: movie
        onOpened: hasSound => view.session.videoLoaded(view.tabId, hasSound)
        onFailed: reason => view.session.videoFailed(view.tabId, reason)
        onEndedChanged: {
            if (ended)
                view.session.videoEnded(view.tabId)
        }
    }
    Binding {
        target: movie
        property: "volume"
        value: view.volume
    }
    Connections {
        target: view.session
        function onLoadVideo(id, path, paused) {
            if (id === view.tabId)
                movie.openPath(path, paused)
        }
        function onPlayVideo(id) {
            if (id === view.tabId)
                movie.play()
        }
        function onPauseVideo(id) {
            if (id === view.tabId)
                movie.pause()
        }
    }
    MpvVideoItem {
        anchors.fill: parent
        player: movie
    }
    Text {
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 48)
        visible: !movie.loaded && movie.error
        text: movie.error
        textFormat: Text.PlainText
        color: Theme.danger
        font.pixelSize: Theme.textSize
        wrapMode: Text.Wrap
    }
}
