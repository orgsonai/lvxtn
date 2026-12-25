import QtQuick
import QtQuick.Shapes
import Lvxtn

// 欄を置く所。左・右に付けるか、浮かせる。欄はこれに重ねて置き、見出しを引くと動く
Item {
    id: placer

    property string place: "left"  // 覚えている置き方: left / right / float
    property string spot: ""       // 浮かせた時の場所と大きさ "x,y,幅,高さ"
    property rect room             // 使ってよい所
    property real dockWidth: 280
    property bool sheet: false     // 窓が細くて選べない時。大きさは sheetSize で、右下に出す
    property size sheetSize
    property bool movable: true
    property real grip: Theme.target // 見出しの高さ
    signal placed(string place, string spot)

    property bool moving: false
    property rect live             // 動かしている間の場所
    readonly property string now: sheet ? "sheet" : moving ? "float" : place
    readonly property bool docked: now === "left" || now === "right"
    // 離すと付く側
    readonly property string near: !moving ? "" : mover.at.x < room.x + 24 ? "left" : mover.at.x > room.x + room.width - 24 ? "right" : ""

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
        Item {
            width: parent.width
            height: placer.grip
            DragHandler {
                id: mover
                property point at: centroid.scenePosition
                property point last
                target: null
                enabled: placer.movable && !placer.sheet
                dragThreshold: 6 // 中のスクロールより先に始める
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onActiveChanged: {
                    if (active) {
                        last = centroid.scenePressPosition
                        placer.begin()
                    } else if (placer.moving) {
                        placer.finish(placer.near)
                    }
                }
                onAtChanged: {
                    if (!active || !placer.moving)
                        return
                    const box = placer.live
                    placer.live = placer.kept(Qt.rect(box.x + at.x - last.x, box.y + at.y - last.y, box.width, box.height))
                    last = at
                }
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
