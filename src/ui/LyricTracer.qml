pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Lvxtn

// 今の行を引いてなぞり、その長さを秒で決める。決めた所は、流すと端から色が進む
ColumnLayout {
    id: tracer

    required property var maker // LyricMaker
    required property MpvPlayer player
    readonly property bool chosen: part !== null
    signal said(string text)
    signal toggled // 再生・一時停止
    signal done    // キー操作を画面へ戻す

    property int from: -1
    property int to: -1
    readonly property int row: maker.row
    readonly property var units: (maker.revision, visible ? maker.units() : [])
    readonly property var part: (maker.revision, from < 0 ? null : maker.reach(from, to))
    readonly property real start: (maker.revision, maker.startOf(row))
    property real sung: 0
    onRowChanged: from = -1

    function clock(seconds: real): string {
        const all = Math.round(seconds * 100)
        return Math.floor(all / 6000) + ":" + String(Math.floor(all / 100) % 60).padStart(2, "0") + "." + String(all % 100).padStart(2, "0")
    }
    // 1:23.4 でも 83.4 でも、全角でもよい。読めなければ NaN
    function read(words: string): real {
        const plain = words.replace(/[０-９．：]/g, c => String.fromCharCode(c.charCodeAt(0) - 0xfee0)).trim()
        if (!/^(\d+:)?\d*\.?\d+$/.test(plain))
            return NaN
        const parts = plain.split(":")
        return parts.length > 1 ? parseInt(parts[0]) * 60 + parseFloat(parts[1]) : parseFloat(plain)
    }
    function trace(seconds: real) {
        if (!chosen)
            return
        if (part.start < 0) {
            said(qsTr("先に、この行の歌い出しを決めてください"))
            begin.forceActiveFocus()
        } else if (!(seconds >= 0.01) || !maker.trace(from, to, seconds)) {
            said(qsTr("長さを秒で入れてください"))
        } else {
            from = -1
            done()
        }
    }
    // 流しながら押した時。なぞってあればそこまでの長さ、まだなら行の歌い出し
    function markHere() {
        const now = player.exactPosition()
        if (!chosen || part.start < 0)
            maker.setStart(now)
        else
            trace(now - part.start)
    }

    spacing: 8
    Connections {
        target: tracer.player
        enabled: tracer.visible
        function onPositionChanged() { tracer.sung = tracer.maker.sung(tracer.row, tracer.player.position) }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    Item {
        Layout.fillWidth: true
        implicitHeight: words.height + 16
        Flow {
            id: words
            y: 8
            width: parent.width
            Repeater {
                id: letters
                model: tracer.units
                delegate: Item {
                    id: letter
                    required property int index
                    required property var modelData
                    readonly property bool held: tracer.chosen && index >= tracer.part.from && index <= tracer.part.to
                    width: plain.width
                    height: plain.height + 8
                    Rectangle {
                        anchors.fill: parent
                        visible: letter.held
                        color: Theme.raised
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: Theme.ink }
                    }
                    Text {
                        id: plain
                        y: 4
                        text: letter.modelData.text
                        textFormat: Text.PlainText
                        color: letter.modelData.traced || letter.held ? Theme.ink : Theme.sub
                        font.pixelSize: Theme.textSize * 2
                    }
                    Item {
                        y: 4
                        width: plain.width * Math.max(0, Math.min(1, tracer.sung - letter.index))
                        height: plain.height
                        clip: true
                        Text { text: plain.text; textFormat: Text.PlainText; color: Theme.accent; font: plain.font }
                    }
                }
            }
        }
        MouseArea {
            anchors.fill: words
            cursorShape: Qt.IBeamCursor
            preventStealing: true
            Accessible.name: qsTr("引いてなぞる歌詞")
            // 行の外へ出ても、一番近い字を選ぶ
            function near(x: real, y: real): int {
                let best = -1, least = Infinity
                for (let i = 0; i < letters.count; ++i) {
                    const item = letters.itemAt(i)
                    const dx = Math.max(item.x - x, 0, x - item.x - item.width)
                    const dy = Math.max(item.y - y, 0, y - item.y - item.height)
                    if (dx + dy * 20 < least) {
                        least = dx + dy * 20
                        best = i
                    }
                }
                return best
            }
            onPressed: mouse => tracer.from = tracer.to = near(mouse.x, mouse.y)
            onPositionChanged: mouse => {
                if (pressed)
                    tracer.to = near(mouse.x, mouse.y)
            }
            onReleased: {
                if (!tracer.chosen)
                    return
                length.text = tracer.part.length > 0 ? tracer.part.length.toFixed(2) : ""
                length.forceActiveFocus()
                length.selectAll()
            }
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        component Label: Text {
            height: Theme.target
            verticalAlignment: Text.AlignVCenter
            color: Theme.sub
            font.pixelSize: Theme.smallSize
        }
        Label { text: qsTr("歌い出し") }
        Field {
            id: begin
            width: 96
            text: tracer.start < 0 ? "" : tracer.clock(tracer.start)
            placeholderText: "0:00.00"
            Accessible.name: qsTr("この行の歌い出し")
            onAccepted: {
                const seconds = tracer.read(text)
                if (seconds >= 0)
                    tracer.maker.setStart(seconds)
                else
                    tracer.said(qsTr("1:23.45 か、秒で入れてください"))
                text = Qt.binding(() => tracer.start < 0 ? "" : tracer.clock(tracer.start))
                tracer.done()
            }
            Keys.onEscapePressed: {
                text = Qt.binding(() => tracer.start < 0 ? "" : tracer.clock(tracer.start))
                tracer.done()
            }
        }
        Label { text: qsTr("なぞった所の長さ") }
        Field {
            id: length
            width: 80
            enabled: tracer.chosen
            opacity: enabled ? 1 : 0.4
            placeholderText: "0.00"
            Accessible.name: qsTr("なぞった所の長さ（秒）")
            onAccepted: tracer.trace(tracer.read(text))
            Keys.onSpacePressed: tracer.markHere() // なぞった後は、この欄にいる
            Keys.onEscapePressed: {
                tracer.from = -1
                tracer.done()
            }
            onEnabledChanged: if (!enabled) text = ""
        }
        Label { text: qsTr("秒") }
        FlatButton {
            text: qsTr("決める")
            enabled: tracer.chosen
            onClicked: tracer.trace(tracer.read(length.text))
        }
        FlatButton {
            text: qsTr("この行を聴く")
            enabled: tracer.start >= 0
            focusPolicy: Qt.NoFocus
            onClicked: {
                tracer.player.seekTo(Math.max(0, tracer.start - 1))
                if (tracer.player.paused || tracer.player.ended)
                    tracer.toggled()
            }
        }
    }
}
