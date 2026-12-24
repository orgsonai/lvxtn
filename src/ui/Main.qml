import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Lvxtn
import Lvxtn.Core

ApplicationWindow {
    id: window

    property string startPath: ""
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property bool barShown: !fullscreen || idle.running || movie.paused || barHover.hovered
    property int visibilityBefore: Window.Windowed

    width: 1120
    height: 700
    minimumWidth: 360
    minimumHeight: 240
    visible: true
    title: movie.name ? movie.name + " — LVXTN" : "LVXTN"
    color: Theme.ground

    // 操作の名前から、することを選ぶ。キーやボタンの名前はここに出てこない
    function run(action: string) {
        switch (action) {
        case "file.open": fileDialog.open(); break
        case "file.openDisc": movie.openDiscDrive(); break
        case "play.toggle": movie.togglePause(); break
        case "volume.up":
        case "video.volumeUp": movie.volume += 5; break
        case "volume.down":
        case "video.volumeDown": movie.volume -= 5; break
        case "window.fullscreen": setFullscreen(!fullscreen); break
        case "window.leaveFullscreen": setFullscreen(false); break
        case "video.back": movie.seekBy(-5); break
        case "video.forward": movie.seekBy(5); break
        case "video.nextSection": movie.stepSection(1); break
        case "video.previousSection": movie.stepSection(-1); break
        case "video.discMenu": movie.discCommand("menu"); break
        case "disc.up": movie.discCommand("up"); break
        case "disc.down": movie.discCommand("down"); break
        case "disc.left": movie.discCommand("left"); break
        case "disc.right": movie.discCommand("right"); break
        case "disc.select": movie.discCommand("select"); break
        case "disc.previous": movie.discCommand("prev"); break
        case "disc.click":
            movie.discPointer(Qt.point(pointer.mouseX, pointer.mouseY), Qt.size(video.width, video.height), true)
            break
        default: console.warn("まだ無い操作:", action)
        }
    }

    function dispatch(input: string): bool {
        const context = movie.discMenu ? Actions.DiscMenu : movie.loaded ? Actions.Video : Actions.Common
        const action = actions.lookup(context, input)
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

    Component.onCompleted: {
        if (startPath)
            movie.openPath(startPath)
    }

    Actions { id: actions }
    MpvPlayer { id: movie }

    Timer {
        id: idle
        interval: 2000
    }

    FileDialog {
        id: fileDialog
        title: qsTr("ファイルを開く")
        onAccepted: movie.openUrl(selectedFile)
    }

    Item {
        id: stage
        anchors.fill: parent
        focus: true

        Keys.onPressed: event => event.accepted = window.dispatch(actions.fromKey(event.key, event.modifiers))

        MpvVideoItem {
            id: video
            anchors.fill: parent
            anchors.bottomMargin: window.fullscreen ? 0 : bar.height
            player: movie
        }

        MouseArea {
            id: pointer
            anchors.fill: video
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            cursorShape: window.barShown ? Qt.ArrowCursor : Qt.BlankCursor
            onPositionChanged: mouse => {
                idle.restart()
                if (movie.discMenu)
                    movie.discPointer(Qt.point(mouse.x, mouse.y), Qt.size(width, height), false)
            }
            onPressed: stage.forceActiveFocus()
            onClicked: mouse => window.dispatch(actions.fromMouse(mouse.button, mouse.modifiers, false))
            onDoubleClicked: mouse => window.dispatch(actions.fromMouse(mouse.button, mouse.modifiers, true))
            onWheel: wheel => window.dispatch(actions.fromWheel(wheel.angleDelta.y, wheel.modifiers))
        }

        DropArea {
            id: drop
            anchors.fill: parent
            onDropped: event => {
                if (event.hasUrls)
                    movie.openUrl(event.urls[0])
            }
        }

        // 何も開いていない時
        Column {
            anchors.centerIn: video
            width: Math.min(420, video.width - 48)
            visible: !movie.loaded
            spacing: 20

            Text {
                width: parent.width
                text: drop.containsDrag ? qsTr("離すと開きます") : qsTr("動画か DVD を、ここに落とす")
                color: Theme.ink
                font.pixelSize: Theme.titleSize
                wrapMode: Text.Wrap
            }
            Row {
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
            }
            Text {
                width: parent.width
                visible: text
                text: movie.error
                textFormat: Text.PlainText
                color: Theme.danger
                font.pixelSize: Theme.textSize
                wrapMode: Text.Wrap
            }
        }

        ControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            player: movie
            fullscreen: window.fullscreen
            enabled: window.barShown
            opacity: window.barShown ? 1 : 0
            onRun: action => window.run(action)
            Behavior on opacity { NumberAnimation { duration: Theme.fade } }
            HoverHandler { id: barHover }
        }
    }
}
