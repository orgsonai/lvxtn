import QtQuick
import Lvxtn

// 帯を隠している間に位置や音量を変えた時、下の端に少しだけ出す再生位置の線
Rectangle {
    id: line

    required property MpvPlayer player // 無ければ null
    property bool hidden: false        // 帯が隠れている
    function glance() { shown.restart() }

    anchors.left: parent?.left
    anchors.right: parent?.right
    anchors.bottom: parent?.bottom
    height: 4
    visible: shown.running && hidden && player !== null && player.loaded && player.duration > 0
    color: Theme.line
    Rectangle {
        width: line.visible ? Math.min(1, line.player.position / line.player.duration) * parent.width : 0
        height: parent.height
        color: Theme.accent
    }
    Timer { id: shown; interval: Theme.glance }
}
