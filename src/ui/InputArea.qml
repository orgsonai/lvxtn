import QtQuick
import QtQuick.Controls.Basic
import Lvxtn
import Lvxtn.Core

// 絵の上のマウス。クリック・ドラッグ・ホイールを、割り当てを引ける名前にして渡す
MouseArea {
    id: area

    required property Actions actions
    required property var scene // 今の場面を返す関数
    signal input(string name)   // 押した・回した
    signal dragged(string action, point distance)

    // 絵に描く間は、割り当てを引かずに位置だけを渡す。pressing の中で決める
    property bool drawing: false
    signal pressing(var mouse)
    signal drawn(string what, point at) // press / move / release

    property point from
    property string dragging: ""
    property bool moved: false
    readonly property int slack: 24 // これだけずれても、同じ所を押したことにする
    property double pressedAt: 0
    property double clickedAt: 0
    property point clickedFrom
    property int clickedButton: 0

    acceptedButtons: Qt.AllButtons
    hoverEnabled: true
    onPositionChanged: mouse => {
        const at = Qt.point(mouse.x, mouse.y)
        if (drawing) {
            drawn("move", at)
            return
        }
        if (!pressed)
            return
        const distance = Qt.point(at.x - from.x, at.y - from.y)
        const far = Math.hypot(distance.x, distance.y)
        // 押した時の手ぶれは、ドラッグにしない
        if (!moved && (far < Application.styleHints.startDragDistance || (far < slack && Date.now() - pressedAt < 200)))
            return
        moved = true
        from = at
        if (dragging)
            dragged(dragging, distance)
    }
    onPressed: mouse => {
        from = Qt.point(mouse.x, mouse.y)
        pressedAt = Date.now()
        pressing(mouse)
        if (drawing) {
            drawn("press", from)
            return
        }
        moved = false
        dragging = actions.lookup(scene(), actions.fromDrag(mouse.button, mouse.modifiers))
    }
    onReleased: {
        if (drawing)
            drawn("release", from)
    }
    onCanceled: {
        if (drawing)
            drawn("release", from)
        drawing = false
    }
    // 再生 / 一時停止は、すぐ効かせる。ダブルクリックだったら、もう一度送って元に戻す。
    // それ以外は、1 回とダブルクリックに別の操作がある時だけ、少し待って区別する
    property string undo: ""
    onClicked: mouse => {
        if (drawing) {
            drawing = false
            return
        }
        if (moved && dragging) {
            undo = ""
            clickedAt = 0
            return
        }
        // Qt は 5 ドットずれるとダブルクリックにしないので、こちらでも見る
        const at = Qt.point(mouse.x, mouse.y)
        if (mouse.button === clickedButton && Date.now() - clickedAt < Application.styleHints.mouseDoubleClickInterval
                && Math.hypot(at.x - clickedFrom.x, at.y - clickedFrom.y) < slack) {
            twice(mouse)
            return
        }
        undo = ""
        clickedAt = Date.now()
        clickedFrom = at
        clickedButton = mouse.button
        const once = actions.fromMouse(mouse.button, mouse.modifiers, false)
        const pair = actions.lookup(scene(), actions.fromMouse(mouse.button, mouse.modifiers, true))
        const first = actions.lookup(scene(), once)
        if (pair && first !== pair && ["video.toggle", "song.toggle", "play.toggle"].includes(first)) {
            undo = once
            input(once)
        } else if (first && pair && first !== pair) {
            click.name = once
            click.restart()
        } else {
            input(once)
        }
    }
    onDoubleClicked: mouse => {
        if (!drawing)
            twice(mouse)
    }
    function twice(mouse) {
        const fresh = Date.now() - clickedAt < Application.styleHints.mouseDoubleClickInterval * 1.5 // 前のクリックの分ではない
        clickedAt = 0
        click.stop()
        dragging = "" // 2 回目を押したまま少し動いても、絵を動かさない
        if (undo && fresh)
            input(undo)
        undo = ""
        input(actions.fromMouse(mouse.button, mouse.modifiers, true))
    }
    Timer {
        id: click
        property string name: ""
        interval: Application.styleHints.mouseDoubleClickInterval
        onTriggered: area.input(click.name)
    }
    // タッチパッドや細かく回るホイールは、少しずつ何度も届く。1 目盛り分たまったら 1 回にする
    property real turned: 0
    onWheel: wheel => {
        const delta = wheel.angleDelta.y || (wheel.modifiers & Qt.AltModifier ? wheel.angleDelta.x : 0) // Alt を押すと、横の回転として届くことがある
        if (turned * delta < 0)
            turned = 0
        turned += delta
        while (Math.abs(turned) >= 120) {
            input(actions.fromWheel(turned, wheel.modifiers))
            turned -= Math.sign(turned) * 120
        }
    }
}
