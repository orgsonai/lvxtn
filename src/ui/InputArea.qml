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
        if (!moved && Math.hypot(distance.x, distance.y) < Application.styleHints.startDragDistance)
            return
        moved = true
        from = at
        if (dragging)
            dragged(dragging, distance)
    }
    onPressed: mouse => {
        from = Qt.point(mouse.x, mouse.y)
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
    // 1 回とダブルクリックに別の操作がある時だけ、少し待って区別する
    onClicked: mouse => {
        if (drawing) {
            drawing = false
            return
        }
        if (moved && dragging)
            return
        const once = actions.fromMouse(mouse.button, mouse.modifiers, false)
        const twice = actions.lookup(scene(), actions.fromMouse(mouse.button, mouse.modifiers, true))
        const first = actions.lookup(scene(), once)
        if (first && twice && first !== twice) {
            click.name = once
            click.restart()
        } else {
            input(once)
        }
    }
    onDoubleClicked: mouse => {
        if (drawing)
            return
        click.stop()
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
        const delta = wheel.angleDelta.y
        if (turned * delta < 0)
            turned = 0
        turned += delta
        while (Math.abs(turned) >= 120) {
            input(actions.fromWheel(turned, wheel.modifiers))
            turned -= Math.sign(turned) * 120
        }
    }
}
