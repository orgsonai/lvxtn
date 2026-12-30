pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn
import Lvxtn.Core

// 切り離したタブの窓。絵と操作の帯だけを出す。閉じると、タブを閉じたことになる
ApplicationWindow {
    id: window

    required property var tab // Main.qml の、タブ 1 枚分
    required property var session
    required property Actions actions
    required property var prefs
    property real volume: 100
    property bool muted: false
    readonly property alias place: place // ここへ絵を入れる
    readonly property MpvPlayer movie: tab?.movie ?? null
    readonly property AnimatedPicture animation: (tab?.picture as ImageView)?.animation ?? null
    readonly property bool fullscreen: visibility === Window.FullScreen
    property int visibilityBefore: Window.Windowed
    // 全画面では、マウスが下の端に来た時だけ帯を出す
    property bool barOut: false
    readonly property bool barShown: !fullscreen || barOut
    onVolumeChanged: {
        if (active) {
            flash.show(qsTr("音量 %1").arg(Math.round(volume)), Theme.glance)
            line.glance()
        }
    }

    signal shared(string action) // 音楽や音量など、アプリ全体の操作
    signal volumeMoved(real value)
    signal shotAsked(bool original)

    transientParent: null // 元の窓の後ろにも行けるように
    width: 800
    height: 500
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: (tab?.title ?? "") + " — LVXTN"
    color: Theme.ground
    onClosing: close => {
        close.accepted = false // 片付けは、タブが無くなった時に行う
        if (prefs["tabs.ask"] && !closing.confirmed && movie && movie.loaded && !movie.ended) {
            if (visibility === Window.Minimized)
                showNormal()
            requestActivate()
            closing.ask()
        } else {
            session.closeApart(tab.tabId)
        }
    }

    function run(action: string) {
        switch (action) {
        case "tab.detach": session.attach(tab.tabId); break
        case "view.menu": screenMenu.open(); break
        case "tab.close": session.closeApart(tab.tabId); break
        case "window.fullscreen": setFullscreen(!fullscreen); break
        case "window.leaveFullscreen": setFullscreen(false); break
        case "play.toggle":
        case "video.toggle":
            if (movie)
                session.toggleApart(tab.tabId)
            else if (action === "play.toggle" && animation)
                animation.playing = !animation.playing
            break
        case "file.next":
        case "image.next": session.stepApart(tab.tabId, 1); break
        case "file.previous":
        case "image.previous": session.stepApart(tab.tabId, -1); break
        case "shot.seen": shotAsked(false); break
        case "shot.original": shotAsked(true); break
        case "play.repeat":
        case "image.spread":
        case "image.pageWay":
        case "image.ai":
        case "image.aiKind":
        case "video.ai":
        case "video.aiKind":
        case "video.volumeUp":
        case "video.volumeDown": shared(action); break
        default:
            // 一覧や設定のような、この窓に無いものは何もしない
            if (!acts.run(action) && (action.startsWith("music.") || action.startsWith("volume.")))
                shared(action)
        }
    }
    function scene(): int { return tab?.kind === "image" ? Actions.Image : Actions.Video }
    function dispatch(input: string): bool {
        let action = actions.lookup(scene(), input)
        if (prefs["image.pageWay"] === "left")
            action = actions.turned(action, input)
        if (action === "window.fullscreen" && input.endsWith("Double"))
            tab.look.recentre()
        if (action)
            run(action)
        return action !== ""
    }
    function setFullscreen(on: bool) {
        if (on === fullscreen)
            return
        if (on) {
            visibilityBefore = visibility
            idle.restart()
            showFullScreen()
        } else {
            visibility = visibilityBefore
        }
    }

    ScreenMenu {
        id: screenMenu
        actions: window.actions
        apart: true
        kind: window.tab?.kind ?? ""
        fullscreen: window.fullscreen
        animated: window.animation !== null
        prefs: window.prefs
        onRun: action => window.run(action)
    }

    ViewActions {
        id: acts
        movie: window.movie
        look: window.tab?.look ?? null
        tint: window.tab?.tint ?? null
        animation: window.animation
        view: window.tab?.video ?? null
        prefs: window.prefs
        spot: () => pointer.containsMouse ? Qt.point(pointer.mouseX, pointer.mouseY)
                                          : Qt.point(pointer.width / 2, pointer.height / 2)
        onSaid: (text, time) => flash.show(text, time)
        onMoved: line.glance()
        onPauseAsked: window.session.toggleApart(window.tab.tabId)
    }
    Awake { active: window.movie !== null && window.movie.loaded && !window.movie.paused && !window.movie.ended }
    Timer {
        id: idle
        interval: window.prefs["look.hideAfter"] * 1000
    }

    Item {
        id: stage
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            const input = window.actions.fromKey(event.key, event.modifiers)
            if (!event.isAutoRepeat && input)
                window.actions.hold(event.key)
            if (window.actions.leads(input))
                stage.waitingKey = input
            else
                event.accepted = window.dispatch(input)
        }
        property string waitingKey: ""
        Keys.onReleased: event => {
            if (event.isAutoRepeat || !window.actions.fromKey(event.key, 0))
                return
            const input = window.actions.heldUsed() ? "" : waitingKey
            waitingKey = ""
            window.actions.hold(0)
            if (input)
                window.dispatch(input)
        }

        Item {
            id: place
            anchors.fill: parent
            anchors.bottomMargin: window.fullscreen ? 0 : bar.height
        }
        InputArea {
            id: pointer
            anchors.fill: place
            cursorShape: window.barShown || idle.running ? Qt.ArrowCursor : Qt.BlankCursor
            actions: window.actions
            scene: window.scene
            onInput: name => window.dispatch(name)
            onDragged: (action, distance) => {
                if (action === "image.pan" || action === "video.pan")
                    window.tab.look.panBy(distance)
            }
            onPressing: stage.forceActiveFocus()
            onPositionChanged: idle.restart()
        }
        HoverHandler {
            id: where
            function look() {
                const y = point.position.y
                window.barOut = window.fullscreen && (bar.held || (hovered && (y >= stage.height - 4 || (window.barOut && y >= bar.y - Theme.barSlack))))
            }
            onPointChanged: look()
            onHoveredChanged: look()
        }
        Flash { id: flash }
        AskStrip {
            id: closing
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: window.barShown ? bar.height : 0
            text: (window.movie?.paused ? qsTr("「%1」が一時停止中です。") : qsTr("「%1」を再生中です。")).arg(window.tab?.title ?? "")
                + qsTr("この窓を閉じますか？")
            onAccepted: window.close()
            onStayed: stage.forceActiveFocus()
        }
        PlaceLine {
            id: line
            player: window.movie
            hidden: !window.barShown
        }
        ControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            visible: window.barShown
            apart: true
            player: window.movie
            isVideo: window.movie !== null
            peekPath: window.movie !== null && window.prefs["video.peek"] && (window.prefs["net.peek"] || !window.session.isAway(window.tab.path)) ? window.tab.path : ""
            title: window.tab?.title ?? ""
            animation: window.animation
            look: window.tab?.look ?? null
            volume: window.volume
            muted: window.muted
            repeat: window.prefs["play.repeat"] === "off" ? "off" : "one" // この窓では、その 1 本だけ
            fullscreen: window.fullscreen
            low: window.fullscreen && window.prefs["look.seekBar"] === "bottom"
            onRun: action => window.run(action)
            onVolumeMoved: value => window.volumeMoved(value)
        }
    }
}
