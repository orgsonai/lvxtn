import QtQuick
import Lvxtn

// 変えた値を少しの間だけ出す
Rectangle {
    id: flash

    property real room: parent ? parent.width : 0 // 使ってよい幅

    function show(text: string, time = 1500) {
        said.text = text
        fading.interval = time
        fading.restart()
    }

    x: 16
    y: 16
    width: said.width + 24
    height: said.height + 16
    visible: fading.running
    color: Theme.surface
    border.color: Theme.line
    Text {
        id: said
        anchors.centerIn: parent
        width: Math.min(implicitWidth, flash.room - 56)
        textFormat: Text.PlainText
        color: Theme.ink
        font.pixelSize: Theme.textSize
        elide: Text.ElideMiddle
    }
    Timer { id: fading; interval: 1500 }
}
