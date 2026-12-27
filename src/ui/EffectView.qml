pragma ComponentBehavior: Bound

import QtQuick
import Lvxtn
import Lvxtn.Core

// 音楽のタブに流す映像。2 枚を重ね、次のものを上の 1 枚に、まだらに染み出させて替える。
// 前のものもその間は動き続け、同じ音と同じ時の流れを使うので、途中で跳ばない
Rectangle {
    id: view

    required property var deck // EffectDeck
    required property MpvPlayer player
    property string song: ""
    property double songStart: 0
    property double songEnd: 0

    readonly property bool playing: player.loaded && !player.paused && !player.ended
    readonly property bool shifting: shift.running
    property real quality: 1 // GPU が間に合わない時に下げる

    color: "#050507" // 明るい見た目の時も、映像の地は暗いまま

    Rhythm { id: rhythm }
    // 見ている間だけ調べる
    readonly property string reading: visible && deck.now !== "" ? song : ""
    onReadingChanged: Qt.callLater(read)
    onSongStartChanged: Qt.callLater(read)
    function read() {
        if (reading !== "")
            rhythm.open(reading, songStart, songEnd)
    }

    property real tone: Math.random()
    FrameAnimation {
        id: frames
        property real slow: 0
        property real before: 0 // 粗くする前の、1 枚にかかった時間
        property bool settled: false
        running: view.visible && (view.playing || !rhythm.still || view.shifting)
        // 重さはエフェクトごとに違う。前のもののために粗くしたままにしない
        function fresh() {
            view.quality = 1
            before = 0
            slow = -0.5
            settled = false
        }
        onTriggered: {
            rhythm.advance(frameTime, view.player.position, view.playing)
            view.tone = (view.tone + frameTime * 0.006) % 1
            // 1 秒続けて間に合わなければ、細かさを 1 段落とす。
            // 落としても速くならなければ、もともと遅い画面（30 Hz など）なので、元の細かさに戻す
            if (view.shifting) { // 2 枚描いている間の重さは、数えない
                slow = -0.5
                return
            }
            slow = smoothFrameTime > 1 / 38 ? slow + frameTime : Math.min(slow, 0) + (slow < 0 ? frameTime : 0)
            if (settled || slow < 1)
                return
            if (before > 0 && smoothFrameTime > before * 0.9) {
                view.quality = 1
                settled = true
            } else if (view.quality > 0.4) {
                before = smoothFrameTime
                view.quality *= 0.72
                slow = -1
            }
        }
    }

    component Sheet: ShaderEffect {
        property string effect: ""
        property string drawn: "bars" // 空にすると、Qt の既定のものに替わってしまう。隠すだけにして、前のものを残す
        onEffectChanged: if (effect !== "") drawn = effect
        property real reveal: 1
        property real seed: 0
        readonly property real flow: rhythm.flow
        readonly property real tone: view.tone
        readonly property vector4d low: rhythm.low
        readonly property vector4d mid: rhythm.mid
        readonly property vector4d high: rhythm.high
        readonly property vector4d treble: rhythm.top
        readonly property vector4d pulse: rhythm.pulse
        readonly property matrix4x4 crest: rhythm.crest
        readonly property matrix4x4 wave0: rhythm.wave0
        readonly property matrix4x4 wave1: rhythm.wave1
        readonly property matrix4x4 wave2: rhythm.wave2
        readonly property matrix4x4 wave3: rhythm.wave3
        readonly property matrix4x4 haze: rhythm.haze
        readonly property matrix4x4 shots: rhythm.shots
        readonly property real ride: rhythm.ride
        readonly property real pace: rhythm.pace
        readonly property vector2d size: Qt.vector2d(Math.max(1, width), Math.max(1, height))
        anchors.fill: parent
        visible: effect !== ""
        fragmentShader: "qrc:/qt/qml/Lvxtn/src/shaders/effects/" + drawn + ".frag.qsb"
    }
    Item {
        id: sheets
        anchors.fill: parent
        // 大きな画面では、少し粗く描いてから引き伸ばす
        readonly property real dots: Math.min(1, 1920 / Math.max(1, width * Screen.devicePixelRatio)) * view.quality * Screen.devicePixelRatio
        layer.enabled: true
        layer.smooth: true
        layer.textureSize: Qt.size(Math.max(1, Math.round(width * dots)), Math.max(1, Math.round(height * dots)))
        Sheet { id: below }
        Sheet { id: above }
    }

    // 替える。替わっている途中で次を頼まれたら、今のものを急いで終わらせてから続ける
    readonly property string wanted: deck.now
    onWantedChanged: next()
    Component.onCompleted: next()
    property bool byHand: true // ランダムに替わる時だけ、ゆっくり替える
    function next() {
        if (wanted === "") {
            shift.stop()
            above.effect = below.effect = ""
            return
        }
        if (shift.running) {
            shift.stop()
            shift.duration = 300
            shift.from = above.reveal
            shift.start()
            return
        }
        if (wanted === (above.effect || below.effect))
            return
        if (below.effect === "" || !visible) { // 最初の 1 つと、見ていない間は、すぐに出す
            above.effect = ""
            below.effect = wanted
            return
        }
        above.reveal = 0
        above.seed = Math.random() * 100
        above.effect = wanted
        shift.duration = byHand ? 1200 : 4000
        shift.from = 0
        shift.start()
    }
    NumberAnimation {
        id: shift
        target: above
        property: "reveal"
        to: 1
        easing.type: Easing.InOutSine
        onFinished: {
            // 下の 1 枚に移してから、上を空ける。同じ絵なので、入れ替わりは見えない
            below.effect = above.effect
            above.effect = ""
            frames.fresh()
            view.next()
        }
    }

    Timer {
        interval: view.seconds * 1000
        running: view.visible && view.playing && view.deck.random && view.deck.now !== ""
        repeat: true
        onTriggered: {
            view.byHand = false
            view.deck.turn()
            view.byHand = true
        }
    }
    property int seconds: 30
}
