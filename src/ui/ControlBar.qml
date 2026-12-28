pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 今鳴っているものの操作。画面がどう変わっても、いつもこの 1 本。
// 再生位置は帯の上端いっぱいに引き、窓が細くても一番長く取る。帯が隠れる時は、設定で下の端にもできる（low）
Rectangle {
    id: bar

    required property MpvPlayer player // 動画か音楽。何も無ければ null
    property string title: ""
    property bool isVideo: false
    property string peekPath: ""       // 指した所の絵を出す動画。空なら時刻だけ
    property string musicTitle: ""     // 動画を操作している間の、もう 1 つの音楽
    property bool musicPlaying: false
    property bool song: false          // 音楽のタブを見ている
    property bool effects: false       // エフェクトが入っている
    property bool words: false         // 音楽のタブで、歌詞を出している
    property real volume: 100
    property bool muted: false
    readonly property bool held: seek.pressed || loud.pressed // 線をつかんでいる
    property bool shuffle: false
    property bool steps: false  // 動画を、並びの前後へ動かせる
    property string repeat: "off"      // off・all・one
    property string range: ""          // シャッフルとリピートのかかる範囲
    property AnimatedPicture animation: null // 動く画像を見ている間だけ
    property bool sound: false         // 音の出るものがある
    property bool shaped: false        // イコライザーがかかっている
    property bool colorful: false      // 色を変えられるものが出ている
    property bool colored: false       // 色を変えている
    property var look: null            // 画像か動画を見ている間の ImageState
    property bool fullscreen: false
    // 設定で選んだ時の、隠れたり出たりする帯。隠れている間に出す細い線（PlaceLine）と同じ所に、再生位置の線を置く。
    // 線をつかみに行って帯が出ても、線が動かないように
    property bool low: false
    property bool viewingImage: false
    property bool apart: false         // 切り離した窓の帯。その窓でできることだけを出す
    property bool sliding: false       // スライドショーの途中
    readonly property bool ready: player !== null && player.loaded
    readonly property bool menu: ready && player.discMenu
    readonly property bool playing: ready && !player.paused && !player.ended

    signal run(string action)
    signal volumeMoved(real value)

    // 音量の上で回すと、音量が変わる
    component VolumeWheel: WheelHandler {
        property real turned: 0
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            const delta = event.angleDelta.y
            if (turned * delta < 0)
                turned = 0
            turned += delta
            while (Math.abs(turned) >= 120) {
                bar.run(turned > 0 ? "volume.up" : "volume.down")
                turned -= Math.sign(turned) * 120
            }
        }
    }

    implicitHeight: Theme.bar + (low ? 8 : 0)
    color: Theme.surface

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: bar.low ? 2 : 6
        anchors.bottomMargin: bar.low ? seek.height : 0
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: Theme.gap

        Row {
            visible: !bar.apart || bar.isVideo
            FlatButton {
                visible: (!bar.isVideo || bar.steps) && bar.width > 420
                enabled: bar.ready
                text: bar.isVideo ? qsTr("前の動画") : qsTr("前の曲")
                glyph: "M18 5v14L8 12zM6 5h1.6v14H6z"
                glyphFilled: true
                onClicked: bar.run("music.previous")
            }
            FlatButton {
                text: bar.playing ? qsTr("一時停止") : qsTr("再生")
                glyph: bar.playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z"
                glyphFilled: true
                enabled: bar.ready
                onClicked: bar.run("play.toggle")
            }
            FlatButton {
                visible: (!bar.isVideo || bar.steps) && bar.width > 420
                enabled: bar.ready
                text: bar.isVideo ? qsTr("次の動画") : qsTr("次の曲")
                glyph: "M6 5v14l10-7zM16.4 5H18v14h-1.6z"
                glyphFilled: true
                onClicked: bar.run("music.next")
            }
            FlatButton {
                visible: (!bar.isVideo || bar.steps) && bar.width > 520
                text: (bar.shuffle ? qsTr("シャッフル: 入") : qsTr("シャッフル: 切")) + (bar.range ? " — " + bar.range : "")
                glyph: "M4 7h3.5l9 10H20M17 14l3 3-3 3M4 17h3.5l2.6-2.9M13.6 10.2L16.5 7H20M17 4l3 3-3 3"
                on: bar.shuffle
                Accessible.role: Accessible.CheckBox
                Accessible.checked: bar.shuffle
                onClicked: bar.run("music.shuffle")
            }
            FlatButton {
                visible: bar.width > 520
                text: bar.repeat === "one" ? qsTr("リピート: この 1 つ")
                      : (bar.repeat === "all" ? qsTr("リピート: 全体") : qsTr("リピート: 切")) + (bar.range ? " — " + bar.range : "")
                glyph: "M5 11V9.5A2.5 2.5 0 0 1 7.500 7H19M16 4l3 3-3 3M19 13v1.5A2.500 2.500 0 0 1 16.500 17H5M8 14l-3 3 3 3" + (bar.repeat === "one" ? "M11 10.8l1.4-.9v4.4" : "")
                on: bar.repeat !== "off"
                Accessible.role: Accessible.CheckBox
                Accessible.checked: on
                onClicked: bar.run("play.repeat")
            }
        }
        Text {
            visible: bar.ready
            text: !bar.ready ? "" : bar.menu ? qsTr("メニュー")
                                            : Theme.clock(bar.player.position) + " / " + Theme.clock(bar.player.duration)
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            font.features: { "tnum": 1 }
        }
        Text {
            visible: bar.ready && (bar.player.waiting || bar.player.relinking)
            text: !visible ? "" : bar.player.relinking ? qsTr("切れました。つなぎ直しています") : qsTr("読み込み中 %1%").arg(bar.player.waitingPercent)
            color: Theme.ink
            font.pixelSize: Theme.smallSize
            font.features: { "tnum": 1 }
        }
        Text {
            Layout.fillWidth: true
            leftPadding: bar.apart && !bar.isVideo ? 8 : 0
            opacity: width > 60 ? 1 : 0 // 「…」だけになるなら出さない
            text: bar.title
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.textSize
            elide: Theme.cut
        }
        // 動画の帯は動画だけのもの。音楽は、音楽のタブへ移って操作する
        FlatButton {
            visible: bar.isVideo && bar.musicTitle && bar.width > 640
            Layout.maximumWidth: 200
            text: "♪ " + bar.musicTitle
            Accessible.name: qsTr("音楽のタブへ")
            ToolTip.visible: hovered
            ToolTip.text: Accessible.name
            onClicked: bar.run("music.show")
        }
        FlatButton {
            visible: bar.ready && bar.player.disc && !bar.menu
            text: qsTr("ディスクのメニュー")
            onClicked: bar.run("video.discMenu")
        }
        FlatButton {
            visible: bar.isVideo && bar.ready && !bar.menu && !bar.apart && bar.width > 420
            text: qsTr("字幕と音声")
            onClicked: bar.run("video.tracks")
        }
        FlatButton {
            visible: bar.isVideo && bar.ready && bar.player.sections.length > 0 && !bar.menu && !bar.apart && bar.width > 640
            text: qsTr("区切り")
            onClicked: bar.run("video.sections")
        }
        FlatButton {
            visible: bar.ready && bar.player.loopStart >= 0
            text: !visible ? "" : bar.player.loopEnd < 0 ? qsTr("終わりを決める") : qsTr("繰り返しをやめる")
            onClicked: bar.run(bar.player.loopEnd < 0 ? "loop.end" : "loop.clear")
        }
        FlatButton {
            visible: bar.isVideo && bar.ready && bar.player.speed !== 1
            text: qsTr("%1 倍速").arg(bar.ready ? Number(bar.player.speed.toFixed(2)) : 1)
            onClicked: bar.run("video.normalSpeed")
        }
        Row {
            visible: bar.animation !== null
            FlatButton {
                text: qsTr("コマ戻し")
                glyph: "M15 5l-7 7 7 7"
                onClicked: bar.run("image.previousFrame")
            }
            FlatButton {
                text: bar.animation?.playing ? qsTr("動きを止める") : qsTr("動かす")
                glyph: bar.animation?.playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z"
                onClicked: bar.run("image.animate")
            }
            FlatButton {
                text: qsTr("コマ送り")
                glyph: "M9 5l7 7-7 7"
                onClicked: bar.run("image.nextFrame")
            }
            Text {
                height: Theme.target
                leftPadding: 4
                verticalAlignment: Text.AlignVCenter
                text: bar.animation ? (bar.animation.frame + 1) + " / " + bar.animation.frameCount : ""
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                font.features: { "tnum": 1 }
            }
        }
        FlatButton {
            visible: bar.viewingImage && (bar.sliding || bar.width > 720)
            text: qsTr("スライドショー")
            on: bar.sliding
            Accessible.role: Accessible.CheckBox
            Accessible.checked: bar.sliding
            onClicked: bar.run("image.slideshow")
        }
        FlatButton {
            visible: bar.viewingImage && bar.width > 420
            text: qsTr("編集")
            onClicked: bar.run("edit.open")
        }
        FlatButton {
            visible: bar.song && bar.width > 420
            text: qsTr("歌詞")
            on: bar.words
            Accessible.role: Accessible.CheckBox
            Accessible.checked: on
            onClicked: bar.run("view.lyrics")
        }
        FlatButton {
            visible: bar.song && bar.width > 420
            text: qsTr("エフェクト")
            on: bar.effects
            onClicked: bar.run("effect.open")
        }
        FlatButton {
            visible: bar.colorful && !bar.menu && bar.width > 420
            text: qsTr("色")
            on: bar.colored
            onClicked: bar.run("color.open")
        }
        FlatButton {
            visible: bar.look !== null && !bar.look.centred && !bar.menu
            text: qsTr("真ん中に戻す")
            onClicked: bar.run("image.centre")
        }
        FlatButton {
            visible: bar.look !== null && bar.width > 420
            text: bar.look ? Math.round(bar.look.percent) + "%" : ""
            Accessible.name: bar.look?.fitted ? qsTr("等倍にする") : qsTr("窓に合わせる")
            ToolTip.visible: hovered
            ToolTip.text: Accessible.name
            onClicked: bar.run(bar.look.fitted ? "image.actual" : "image.fit")
        }
        FlatButton {
            visible: bar.look !== null && bar.width > 420
            text: qsTr("右に回転")
            glyph: "M18.5 12a6.5 6.5 0 1 1-2.2-4.9L19 9.5M19 4.5v5h-5"
            onClicked: bar.run("image.rotateRight")
        }
        FlatButton {
            visible: bar.sound && !bar.menu && bar.width > 720
            text: qsTr("音")
            on: bar.shaped
            Accessible.name: qsTr("音の調整")
            onClicked: bar.run("sound.open")
        }
        FlatButton {
            visible: (!bar.apart || bar.isVideo) && (bar.muted || bar.width > 520)
            text: bar.muted ? qsTr("消音を戻す") : qsTr("消音")
            glyph: bar.muted ? "M4 9.5v5h3.5L12 19V5L7.5 9.5zM16 9.5l5 5M21 9.5l-5 5"
                             : "M4 9.5v5h3.5L12 19V5L7.5 9.5zM15.5 9a4 4 0 0 1 0 6M18 6.5a8 8 0 0 1 0 11"
            onClicked: bar.run("volume.mute")
            VolumeWheel {}
        }
        SeekBar {
            id: loud
            Layout.preferredWidth: 88
            visible: bar.width > 520 && (!bar.apart || bar.isVideo)
            to: 100
            current: bar.volume
            fill: Theme.sub
            Accessible.name: qsTr("音量")
            onMoved: bar.volumeMoved(value)
            VolumeWheel {}
        }
        FlatButton {
            visible: bar.apart
            text: qsTr("タブに戻す")
            onClicked: bar.run("tab.detach")
        }
        FlatButton {
            text: bar.fullscreen ? qsTr("全画面をやめる") : qsTr("全画面")
            glyph: bar.fullscreen ? "M9 4v5H4M15 4v5h5M9 20v-5H4M15 20v-5h5" : "M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"
            onClicked: bar.run("window.fullscreen")
        }
    }

    SeekBar {
        id: seek
        visible: !bar.apart || bar.isVideo
        width: parent.width
        y: low ? parent.height - height : -height / 2
        low: bar.low
        implicitHeight: 20
        enabled: bar.ready && bar.player.duration > 0 && !bar.menu
        to: bar.ready ? Math.max(1, bar.player.duration) : 1
        current: bar.ready && !bar.menu ? bar.player.position : 0
        Accessible.name: qsTr("再生位置")
        ahead: enabled ? bar.player.ahead : 0
        marks: enabled && bar.isVideo ? bar.player.sections : []
        loopFrom: enabled ? bar.player.loopStart : -1
        loopTo: enabled ? bar.player.loopEnd : -1
        onChosen: value => bar.player.seekTo(value)
    }
    // 指している所の絵と時刻。区切りを指していれば、その名前も
    Rectangle {
        id: peek
        readonly property var mark: seek.marks[seek.pointed] ?? null
        readonly property real at: mark ? mark.start : seek.aim
        readonly property bool pictured: bar.peekPath !== "" && !bar.player?.disc && still.width > 0
        // 少し動かすたびに読み直さないように、線を 240 に分けた所の絵を使う。区切りは、その頭の絵にする
        readonly property real step: Math.max(1, seek.to / 240)
        readonly property real wanted: !visible || !pictured ? -1 : mark ? mark.start + 0.05 : Math.floor(at / step) * step
        property real asked: -1
        onWantedChanged: {
            if (wanted < 0)
                asked = -1
            else if (!asking.running)
                asking.start()
        }
        Timer {
            id: asking
            interval: 120
            onTriggered: peek.asked = peek.wanted
        }
        visible: bar.isVideo && seek.enabled && seek.aim >= 0
        x: Math.max(4, Math.min(bar.width - width - 4, seek.markX(at) - width / 2))
        y: Math.min(0, seek.y) - height - 4
        width: Math.max(markName.width, pictured ? still.width : 0) + 20
        height: markName.height + 12 + (pictured ? still.height + 6 : 0)
        color: Theme.surface
        border.color: Theme.line
        Image {
            id: still
            // 絵が届く前から場所を取り、出た時に大きさが変わらないようにする
            readonly property size film: bar.player?.videoSize ?? Qt.size(0, 0)
            readonly property real fit: film.width > 0 && film.height > 0 ? Math.min(200 / film.width, 150 / film.height) : 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: 6
            width: Math.round(film.width * fit)
            height: Math.round(film.height * fit)
            visible: peek.pictured
            source: peek.asked >= 0 ? "image://frame/" + peek.asked.toFixed(2) + "/" + encodeURIComponent(bar.peekPath) : ""
            asynchronous: true
            retainWhileLoading: true
            smooth: true
        }
        Text {
            id: markName
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 6
            width: Math.min(implicitWidth, bar.width - 28)
            text: Theme.clock(peek.at) + "　" + Math.round(peek.at / seek.to * 100) + "%" + (peek.mark ? "　" + peek.mark.title : "")
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.smallSize
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }
    }
}
