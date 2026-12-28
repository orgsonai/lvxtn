import QtQuick
import QtQuick.Shapes
import Lvxtn

// 欄を置く所。左・右に付けるか、浮かせる。欄はこれに重ねて置き、見出しに Grip を付けると、引いて動かせる
Item {
    id: placer

    property string place: "left"  // 覚えている置き方: left / right / float
    property string spot: ""       // 浮かせた時の場所と大きさ "x,y,幅,高さ"
    property rect room             // 使ってよい所
    property bool stretches: false // 横に付けている時、端を引いて幅を変えられる
    property real wanted: 280      // 覚えている幅
    property real pulled: 0        // 引いている間の幅
    readonly property bool pulling: edge.pressed
    readonly property bool gripped: edge.visible && (edge.containsMouse || edge.pressed) // 端にマウスがある
    property real dockWidth: stretches ? fitted(pulling && pulled > 0 ? pulled : wanted) : 280
    readonly property real least: Math.round(236 * Theme.scale) // 見出しのボタンが収まる幅
    signal stretched(real width)
    // 中の字が読める幅を残し、画面の側もつぶさない
    function fitted(width: real): real {
        return Math.round(Math.max(least, Math.min(width, Math.max(least, room.width - 320))))
    }
    property bool sheet: false     // 窓が細くて選べない時。大きさは sheetSize で、右下に出す
    property size sheetSize
    property bool movable: true
    property point pointed         // 引いている所（Grip から）
    signal placed(string place, string spot)

    property bool moving: false
    property rect live             // 動かしている間の場所
    readonly property string now: sheet ? "sheet" : moving ? "float" : place
    readonly property bool docked: now === "left" || now === "right"
    // 離すと付く側
    readonly property string near: !moving ? "" : pointed.x < room.x + 24 ? "left" : pointed.x > room.x + room.width - 24 ? "right" : ""

    function kept(box: rect): rect {
        const w = Math.max(Math.min(240, room.width), Math.min(room.width, box.width))
        const h = Math.max(Math.min(200, room.height), Math.min(room.height, box.height))
        return Qt.rect(Math.max(room.x, Math.min(room.x + room.width - w, box.x)),
                       Math.max(room.y, Math.min(room.y + room.height - h, box.y)), w, h)
    }
    function saved(): rect {
        const v = spot.split(",").map(Number)
        return v.length === 4 && v.every(n => isFinite(n)) ? Qt.rect(v[0], v[1], v[2], v[3])
                                                           : Qt.rect(room.x + 24, room.y + 24, dockWidth, 480)
    }
    readonly property rect box: now === "sheet" ? Qt.rect(room.x + room.width - sheetSize.width, room.y + room.height - sheetSize.height, sheetSize.width, sheetSize.height)
        : now === "left" ? Qt.rect(room.x, room.y, dockWidth, room.height)
        : now === "right" ? Qt.rect(room.x + room.width - dockWidth, room.y, dockWidth, room.height)
        : moving ? live : kept(saved())
    x: box.x
    y: box.y
    width: box.width
    height: box.height

    function begin() {
        const from = box
        const size = saved()
        live = docked ? kept(Qt.rect(from.x, from.y, size.width, size.height)) : from
        moving = true
    }
    function finish(side: string) {
        const at = [live.x, live.y, live.width, live.height].map(Math.round).join(",")
        moving = false
        placed(side || "float", side ? spot : at)
    }

    // 欄のすき間から、下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    // 欄より前に出す部分
    property Item front: Item {
        parent: placer.parent
        z: 2
        x: placer.x
        y: placer.y
        width: placer.width
        height: placer.height
        visible: placer.visible

        Rectangle {
            anchors.fill: parent
            visible: !placer.sheet
            color: "transparent"
            border.color: Theme.line
        }
        // 横に付けている時の、幅を変える端。ダブルクリックで元の幅
        MouseArea {
            id: edge
            property real grip: 0 // 端と、押した所のずれ
            readonly property bool onLeft: placer.now === "left"
            // 欄の中は送りの棒があるので狭く、外は広く取る
            x: onLeft ? parent.width - 4 : -10
            width: 14
            height: parent.height
            visible: placer.stretches && placer.docked
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SplitHCursor
            function reach(x: real): real {
                const at = mapToItem(placer.parent, x, 0).x
                return onLeft ? at - placer.room.x : placer.room.x + placer.room.width - at
            }
            onPressed: mouse => {
                placer.pulled = 0
                grip = placer.dockWidth - reach(mouse.x)
            }
            onPositionChanged: mouse => {
                if (pressed)
                    placer.pulled = placer.fitted(reach(mouse.x) + grip)
            }
            onReleased: {
                if (placer.pulled > 0)
                    placer.stretched(placer.pulled)
            }
            onDoubleClicked: {
                placer.pulled = 0
                placer.stretched(280)
            }
            Rectangle {
                x: edge.onLeft ? 3 : 9
                width: 2
                height: parent.height
                visible: edge.containsMouse || edge.pressed
                color: Theme.sub
            }
        }
        // 浮かせている時の、大きさを変える角
        Item {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 20
            height: 20
            visible: placer.now === "float" && placer.movable
            HoverHandler { cursorShape: Qt.SizeFDiagCursor }
            Shape {
                anchors.fill: parent
                ShapePath {
                    strokeColor: Theme.sub
                    strokeWidth: 1.6
                    fillColor: "transparent"
                    PathSvg { path: "M16 6L6 16M16 12L12 16" }
                }
            }
            DragHandler {
                id: sizer
                property rect from
                property point by: Qt.point(centroid.scenePosition.x - centroid.scenePressPosition.x, centroid.scenePosition.y - centroid.scenePressPosition.y)
                target: null
                dragThreshold: 2
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onActiveChanged: {
                    if (active) {
                        from = placer.box
                        placer.live = from
                        placer.moving = true
                    } else if (placer.moving) {
                        placer.finish("")
                    }
                }
                onByChanged: {
                    if (active && placer.moving)
                        placer.live = placer.kept(Qt.rect(from.x, from.y, Math.min(from.width + by.x, placer.room.x + placer.room.width - from.x),
                                                          Math.min(from.height + by.y, placer.room.y + placer.room.height - from.y)))
                }
            }
        }
    }
    // 離すと付く側の印
    property Item mark: Rectangle {
        parent: placer.parent
        z: 2
        visible: placer.near !== "" && !sizer.active
        x: placer.near === "left" ? placer.room.x : placer.room.x + placer.room.width - width
        y: placer.room.y
        width: 4
        height: placer.room.height
        color: Theme.ink
    }
}
