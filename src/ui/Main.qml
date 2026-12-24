pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Lvxtn
import Lvxtn.Core

ApplicationWindow {
    id: window

    property var startPaths: []
    property real volume: 100
    property bool listShown: true
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property bool wide: width >= 640
    // 全画面では、マウスを止めると中身だけになる
    readonly property bool barShown: !fullscreen || idle.running || barHover.hovered
    property int visibilityBefore: Window.Windowed
    property MpvPlayer movie: null // 今のタブの動画
    readonly property bool discMenu: movie !== null && movie.discMenu

    width: 1120
    height: 700
    minimumWidth: 360
    minimumHeight: 320
    visible: true
    title: core.title ? core.title + " — LVXTN" : "LVXTN"
    color: Theme.ground
    palette {
        window: Theme.surface
        base: Theme.surface
        windowText: Theme.ink
        text: Theme.ink
        buttonText: Theme.ink
        button: Theme.surface
        light: Theme.raised
        midlight: Theme.raised
        mid: Theme.line
        dark: Theme.sub
        highlight: Theme.raised
        highlightedText: Theme.ink
    }

    // 操作の名前から、することを選ぶ。キーやボタンの名前はここに出てこない
    function run(action: string) {
        const list = core.playlist
        switch (action) {
        case "file.open": fileDialog.open(); break
        case "file.openDisc": core.open("/dev/sr0"); break
        case "file.next": core.openNeighbor(1); break
        case "file.previous": core.openNeighbor(-1); break
        case "image.next": core.openNeighbor(1, true); break
        case "image.previous": core.openNeighbor(-1, true); break
        case "play.toggle": core.toggle(); break
        case "music.toggle": core.toggleMusic(); break
        case "music.next": core.stepMusic(1); break
        case "music.previous": core.stepMusic(-1); break
        case "volume.up":
        case "video.volumeUp": setVolume(volume + 5); break
        case "volume.down":
        case "video.volumeDown": setVolume(volume - 5); break
        case "window.fullscreen": setFullscreen(!fullscreen); break
        case "window.leaveFullscreen": setFullscreen(false); break
        case "tab.new": core.newTab(); break
        case "tab.close": core.close(core.current); break
        case "tab.reopen": core.reopen(); break
        case "tab.next": core.activateNext(1); break
        case "tab.previous": core.activateNext(-1); break
        case "view.list":
            listShown = !listShown
            core.setSetting("list.shown", listShown)
            break
        case "playlist.new": core.newPlaylist(); break
        case "playlist.play": core.playRow(list?.focusRow() ?? -1); break
        case "playlist.selectUp": list?.selectStep(-1); break
        case "playlist.selectDown": list?.selectStep(1); break
        case "playlist.selectAll": list?.selectAll(); break
        case "playlist.moveUp": list?.moveSelected(-1); break
        case "playlist.moveDown": list?.moveSelected(1); break
        case "playlist.remove": list?.removeSelected(); break
        case "video.back": movie?.seekBy(-5); break
        case "video.forward": movie?.seekBy(5); break
        case "video.nextSection": movie?.stepSection(1); break
        case "video.previousSection": movie?.stepSection(-1); break
        case "video.discMenu": movie?.discCommand("menu"); break
        case "disc.up": movie?.discCommand("up"); break
        case "disc.down": movie?.discCommand("down"); break
        case "disc.left": movie?.discCommand("left"); break
        case "disc.right": movie?.discCommand("right"); break
        case "disc.select": movie?.discCommand("select"); break
        case "disc.previous": movie?.discCommand("prev"); break
        case "disc.click":
            movie?.discPointer(Qt.point(pointer.mouseX, pointer.mouseY), Qt.size(pointer.width, pointer.height), true)
            break
        default: console.warn("まだ無い操作:", action)
        }
    }

    function dispatch(input: string): bool {
        let context = Actions.Common
        if (discMenu)
            context = Actions.DiscMenu
        else if (core.kind === "video" || core.kind === "disc" || core.kind === "other")
            context = Actions.Video
        else if (core.kind === "image")
            context = Actions.Image
        else if (core.kind === "playlist")
            context = Actions.Music
        const action = actions.lookup(context, input)
        if (action)
            run(action)
        return action !== ""
    }

    function setVolume(value: real) {
        volume = Math.max(0, Math.min(100, value))
        core.setSetting("volume", volume)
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

    // 今のタブの動画を探し直す
    function findMovie() {
        const view = views.itemAt(core.current)
        movie = view ? view["movie"] : null // qmllint disable missing-property
    }

    Component.onCompleted: {
        volume = core.setting("volume")
        listShown = core.setting("list.shown")
        Theme.dark = core.setting("look.dark")
        core.restore(startPaths)
        findMovie()
    }
    onClosing: core.save()

    Actions { id: actions }

    Session {
        id: core
        onStartMusic: (path, gain) => music.openPath(path, false, gain)
        onResumeMusic: music.play()
        onPauseMusic: music.pause()
        onMusicGainChanged: gain => music.setGain(gain)
        onCurrentChanged: window.findMovie()
        onStageChanged: {
            window.findMovie()
            stage.forceActiveFocus()
        }
        onSettingChanged: key => {
            if (key === "look.dark")
                Theme.dark = core.setting(key)
        }
    }
    MusicPlayer {
        id: music
        onEndedChanged: {
            if (ended)
                core.musicEnded()
        }
        onFailed: reason => core.musicFailed(reason)
    }
    Binding {
        target: music
        property: "volume"
        value: window.volume
    }

    Timer {
        id: idle
        interval: 2000
    }

    FileDialog {
        id: fileDialog
        title: qsTr("ファイルを開く")
        fileMode: FileDialog.OpenFiles
        onAccepted: core.openUrls(selectedFiles)
    }

    Item {
        id: stage
        anchors.fill: parent
        focus: true

        Keys.onPressed: event => event.accepted = window.dispatch(actions.fromKey(event.key, event.modifiers))

        // 画面。タブごとに 1 枚あり、今のものだけを見せる
        Item {
            id: screen
            anchors.fill: parent
            anchors.topMargin: window.fullscreen ? 0 : tabs.height
            anchors.bottomMargin: window.fullscreen ? 0 : bar.height
            anchors.leftMargin: pane.visible && window.wide && !window.fullscreen ? pane.width : 0

            Repeater {
                id: views
                model: core
                delegate: Item {
                    id: tab

                    required property int index
                    required property int tabId
                    required property string kind
                    required property url url
                    required property var playlist
                    readonly property MpvPlayer movie: (videoLoader.item as VideoView)?.player ?? null
                    readonly property bool here: index === core.current

                    anchors.fill: parent
                    visible: here
                    onMovieChanged: {
                        if (here)
                            window.findMovie()
                    }

                    Loader {
                        id: videoLoader
                        anchors.fill: parent
                        active: tab.kind === "video"
                        sourceComponent: VideoView {
                            session: core
                            tabId: tab.tabId
                            volume: window.volume
                        }
                    }
                    Loader {
                        anchors.fill: parent
                        active: tab.kind === "image" && tab.here
                        sourceComponent: ImageView { source: tab.url }
                    }
                    Loader {
                        anchors.fill: parent
                        z: 1 // 曲を選べるよう、下のマウスの受け皿より前に出す
                        active: tab.kind === "playlist" && tab.playlist !== null
                        sourceComponent: PlaylistView {
                            session: core
                            playlist: tab.playlist
                        }
                    }
                }
            }

            MouseArea {
                id: pointer
                anchors.fill: parent
                visible: core.kind !== "playlist"
                acceptedButtons: Qt.AllButtons
                hoverEnabled: true
                cursorShape: window.barShown ? Qt.ArrowCursor : Qt.BlankCursor
                onPositionChanged: mouse => {
                    idle.restart()
                    if (window.discMenu)
                        window.movie.discPointer(Qt.point(mouse.x, mouse.y), Qt.size(width, height), false)
                }
                onPressed: stage.forceActiveFocus()
                onClicked: mouse => window.dispatch(actions.fromMouse(mouse.button, mouse.modifiers, false))
                onDoubleClicked: mouse => window.dispatch(actions.fromMouse(mouse.button, mouse.modifiers, true))
                onWheel: wheel => window.dispatch(actions.fromWheel(wheel.angleDelta.y, wheel.modifiers))
            }

            DropArea {
                id: drop
                anchors.fill: parent
                enabled: core.kind !== "playlist"
                onDropped: event => {
                    if (event.hasUrls)
                        core.openUrls(event.urls)
                }
            }

            // 画面に出すものが無い時
            Column {
                anchors.centerIn: parent
                width: Math.min(500, parent.width - 48)
                visible: core.kind === "" || core.kind === "audio"
                spacing: 20

                Text {
                    width: parent.width
                    text: drop.containsDrag ? qsTr("離すと開きます")
                          : core.kind === "audio" ? core.musicTitle
                          : qsTr("動画・音楽・画像・フォルダを、ここに落とす")
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.titleSize
                    wrapMode: Text.Wrap
                }
                Flow {
                    width: parent.width
                    visible: core.kind === ""
                    spacing: Theme.gap
                    FlatButton {
                        text: qsTr("ファイルを開く")
                        framed: true
                        onClicked: window.run("file.open")
                    }
                    FlatButton {
                        text: qsTr("ディスクを開く")
                        onClicked: window.run("file.openDisc")
                    }
                    FlatButton {
                        text: qsTr("プレイリストを作る")
                        onClicked: window.run("playlist.new")
                    }
                }
            }
        }

        FolderPane {
            id: pane
            anchors.top: tabs.bottom
            anchors.bottom: bar.top
            anchors.left: parent.left
            width: window.wide ? 280 : parent.width
            session: core
            // 細い窓では、開いたら画面をふさがないように閉じる
            visible: window.listShown && window.barShown
            onDone: {
                stage.forceActiveFocus()
                if (!window.wide && core.kind !== "")
                    window.listShown = false
            }
        }

        TabStrip {
            id: tabs
            anchors.left: parent.left
            anchors.right: parent.right
            session: core
            visible: window.barShown
            onRun: action => window.run(action)
        }

        // 起きたことを 1 文で。押すと消える
        Rectangle {
            anchors.left: screen.left
            anchors.right: screen.right
            anchors.bottom: bar.top
            height: note.implicitHeight + 20
            visible: core.message !== ""
            color: Theme.surface
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Text {
                id: note
                anchors.verticalCenter: parent.verticalCenter
                x: 16
                width: parent.width - 32
                text: core.message
                textFormat: Text.PlainText
                color: Theme.ink
                font.pixelSize: Theme.textSize
                wrapMode: Text.Wrap
            }
            TapHandler { onTapped: core.message = "" }
        }

        ControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            player: core.barIsVideo ? window.movie : core.hasMusic ? music : null
            isVideo: core.barIsVideo
            title: core.barIsVideo ? core.title : core.musicTitle
            musicTitle: core.hasMusic ? core.musicTitle : ""
            musicPlaying: core.musicPlaying
            volume: window.volume
            fullscreen: window.fullscreen
            enabled: window.barShown
            opacity: window.barShown ? 1 : 0
            onRun: action => window.run(action)
            onVolumeMoved: value => window.setVolume(value)
            Behavior on opacity { NumberAnimation { duration: Theme.fade } }
            HoverHandler { id: barHover }
        }
    }
}
