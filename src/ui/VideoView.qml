pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import Lvxtn

// 動画 1 本分の画面と再生。動画を開いたタブごとに 1 つ作られる
Item {
    id: view

    required property var session
    required property int tabId
    property real volume: 100
    property bool hardware: true
    property int ahead: 10       // ネットワーク上のものを、全体の何 % 先まで確保するか
    property int aheadMemory: 0
    onAheadChanged: movie.setAhead(ahead, aheadMemory)
    onAheadMemoryChanged: movie.setAhead(ahead, aheadMemory)
    required property var look // ImageState。拡大や回転はタブが持つ
    required property var tint // ColorState
    property bool colored: false
    // 覚えている区切りを渡し直す
    function readSections(): var {
        const known = session.sections.read(path)
        movie.giveSections(known.sections, known.origin)
        return known
    }
    function searchSections() {
        session.sections.search(path, movie.duration, movie.audioTracks.length > 0)
    }
    // 開いてすぐは、長さや動画の中の区切りがまだ届いていない
    Timer {
        id: later
        interval: 1500
        onTriggered: {
            if (view.session.preferences.values["section.search"] && movie.loaded && !movie.disc && movie.duration >= 60
                    && movie.sectionOrigin === "" && !view.session.sections.read(view.path).searched)
                view.searchSections()
        }
    }
    Connections {
        target: view.session.sections
        function onSearched(path) {
            if (path === view.path)
                view.readSections()
        }
    }
    signal started
    signal resumed(real seconds) // 途中から始まった
    property string path: ""
    property real from: 0
    property bool settled: false // path と再生位置が、同じ動画のものになっている
    property bool begun: false   // 開いてから一度は動いた

    function note() {
        if (settled && !movie.disc)
            session.watched(path, movie.ended ? movie.duration : movie.position, movie.duration)
    }
    Component.onDestruction: note()
    Timer {
        interval: 10000
        repeat: true
        running: movie.loaded && !movie.paused
        onTriggered: view.note()
    }
    readonly property alias picture: canvas
    property real subtitleScale: 1
    property int subtitlePosition: 100
    property string subtitleFont: ""
    onSubtitleFontChanged: movie.setSubtitleFont(subtitleFont)
    property bool keepPitch: true
    property var sound: ({ gains: [], headroom: 0 }) // イコライザー。gains が空なら切
    onSoundChanged: movie.setEqualizer(sound.gains, sound.headroom)
    property bool leveling: false // ファイルごとの音量の差をなくす
    onLevelingChanged: movie.setLeveling(leveling)
    property string audioDevice: "auto"
    onAudioDeviceChanged: movie.setAudioDevice(audioDevice)
    onKeepPitchChanged: movie.setKeepPitch(keepPitch)
    property bool enhance: false
    // AI で細かく描き直す: film / anime / 空ならしない。画面に出す大きさより小さい動画だけにかける
    property string ai: ""
    property bool plain: false // 見比べるために、かける前の絵を出す
    property int aiLevel: 0    // 間に合わないたびに 1 つ上がり、軽いものになる
    readonly property bool aiSpent: ai !== "" && aiLevel >= 2 // 一番軽い AI でも間に合わなかった
    readonly property string aiNow: !plain && !aiSpent && look.percent > 101 ? ai : ""
    signal aiLowered(bool spent)
    onAiChanged: aiLevel = 0
    onAiNowChanged: movie.setUpscaler(aiNow, aiLevel)
    onAiLevelChanged: movie.setUpscaler(aiNow, aiLevel)
    readonly property bool edges: enhance || aiSpent
    onEdgesChanged: movie.setEnhance(edges)
    property string deband: "off"
    onDebandChanged: movie.setDeband(deband)
    property string toneMapping: "auto"
    onToneMappingChanged: movie.setToneMapping(toneMapping)
    property string subtitleEncoding: ""
    onSubtitleScaleChanged: movie.setSubtitleStyle(subtitleScale, subtitlePosition)
    onSubtitlePositionChanged: movie.setSubtitleStyle(subtitleScale, subtitlePosition)
    onSubtitleEncodingChanged: movie.setSubtitleEncoding(subtitleEncoding)
    property string aspect: ""
    onAspectChanged: movie.setAspect(aspect)

    Binding { target: view.look; property: "view"; value: Qt.size(view.width, view.height) }
    Binding { target: view.look; property: "pixelRatio"; value: Screen.devicePixelRatio }
    Binding {
        target: view.look
        property: "content"
        value: movie.videoSize
        when: movie.videoSize.width > 0
    }
    Connections {
        target: view.look
        function onChanged() {
            if (!lookSoon.running)
                lookSoon.start()
        }
    }
    // マウスは 1 秒に何百回も動く。画面の 1 コマに 1 回あれば足りる
    Timer {
        id: lookSoon
        interval: 8
        onTriggered: view.showLook()
    }
    function showLook() {
        movie.setLook(look.zoom, look.panPart, look.rotation, look.flipH, look.flipV)
    }
    onHardwareChanged: movie.setHardware(hardware)
    Component.onCompleted: {
        movie.setHardware(hardware)
        movie.setAhead(ahead, aheadMemory)
    }
    readonly property alias player: movie
    onVisibleChanged: {
        if (visible)
            movie.wake()
    }

    MpvPlayer {
        id: movie
        // 見せ方と速さを最初に戻すか続けるかは、タブが started で決める
        onOpened: hasSound => {
            movie.setSubtitleDelay(0)
            movie.setAudioDelay(0)
            view.aiLevel = 0 // 動画が替われば、間に合うかもしれない
            view.started()
            view.begun = !movie.paused
            view.settled = true
            later.restart()
            if (view.from > 0 && !movie.paused)
                view.resumed(view.from)
            view.session.videoLoaded(view.tabId, hasSound)
        }
        onDropping: view.session.enhancer.yieldToVideo()
        onUpscalerTooSlow: {
            ++view.aiLevel
            view.aiLowered(view.aiSpent)
        }
        onSectionsEdited: sections => {
            if (view.settled)
                view.session.sections.keep(view.path, sections)
        }
        onFailed: reason => view.session.videoFailed(view.tabId, reason)
        onPausedChanged: {
            if (!paused)
                view.begun = true
            else
                view.note()
        }
        onEndedChanged: {
            if (ended) {
                view.note()
                view.session.videoEnded(view.tabId)
            }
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
            if (id !== view.tabId)
                return
            view.note()
            view.settled = false
            view.path = path
            view.from = view.session.resumeAt(path)
            movie.openPath(path, paused, view.session.levels.gain(path), view.from)
            view.readSections()
        }
        function onPlayVideo(id) {
            if (id === view.tabId)
                movie.play()
        }
        function onRestVideo(id) {
            if (id === view.tabId)
                movie.rest()
        }
        function onPauseVideo(id) {
            if (id === view.tabId)
                movie.pause()
        }
    }
    Connections {
        target: view.session.levels
        function onChanged() { movie.setGain(view.session.levels.gain(view.path)) }
    }
    // スクリーンショットに色も入るように、色をかけた面をもう 1 つ包む
    Item {
        id: canvas
        anchors.fill: parent
        MpvVideoItem {
            anchors.fill: parent
            player: movie
            layer.enabled: view.colored
            layer.effect: ColorLayer { tint: view.tint }
        }
    }
    // まだ始まっていない時の印。前のタブを戻した時は止まっていて、最初の絵が真っ黒なことも多い
    Rectangle {
        anchors.centerIn: parent
        width: hint.implicitWidth + 40
        height: 104
        visible: movie.loaded && movie.paused && !movie.discMenu && !view.begun
        color: Theme.surface
        border.color: Theme.line
        Accessible.role: Accessible.StaticText
        Accessible.name: hint.text
        Shape {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 16
            width: 40
            height: 40
            ShapePath {
                strokeColor: "transparent"
                fillColor: Theme.ink
                PathSvg { path: "M8 4l28 16L8 36z" }
            }
        }
        Text {
            id: hint
            anchors.horizontalCenter: parent.horizontalCenter
            y: 68
            text: qsTr("止まっています。押すと始まります")
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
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
