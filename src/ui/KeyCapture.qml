pragma ComponentBehavior: Bound

import QtQuick
import Lvxtn

// 割り当てたいキーかマウスを、実際に押してもらう。
// 何でも割り当てられるように、Esc も受け付ける。やめるのはボタンだけ
Rectangle {
    id: capture

    required property var actions
    property string action: ""
    property string pending: ""   // ほかの操作と重なって、返事を待っているもの
    property var conflicts: []
    property string held: ""      // 押しているキー。離すと決まる。その前にマウスを使えば、組み合わせになる
    readonly property bool shown: action !== ""
    signal finished(string action, string input)

    function begin(id: string) {
        action = id
        pending = ""
        conflicts = []
        held = ""
        actions.hold(0)
        forceActiveFocus()
    }
    function end(input: string) {
        const id = action
        action = ""
        held = ""
        actions.hold(0)
        finished(id, input)
    }
    function got(input: string) {
        if (!shown || pending || !input)
            return
        input = actions.holding(input)
        held = ""
        conflicts = actions.bind(action, input)
        if (conflicts.length > 0)
            pending = input
        else
            end(input)
    }

    visible: shown
    color: Theme.ground
    Keys.onPressed: event => {
        // 重なった時の返事は、下のボタンをキーでも選べるように通す
        if (pending)
            return
        event.accepted = true
        const input = actions.fromKey(event.key, event.modifiers)
        if (event.isAutoRepeat || !input)
            return
        held = input
        actions.hold(event.key)
    }
    Keys.onReleased: event => {
        if (pending)
            return
        event.accepted = true
        if (event.isAutoRepeat || !held || !actions.fromKey(event.key, 0))
            return
        const input = held
        actions.hold(0)
        got(input)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        // 1 回押したのか、ダブルクリックの途中かは、少し待たないと分からない
        property point from
        property bool dragged: false
        onPressed: mouse => {
            from = Qt.point(mouse.x, mouse.y)
            dragged = false
        }
        onPositionChanged: mouse => {
            if (Math.hypot(mouse.x - from.x, mouse.y - from.y) >= Application.styleHints.startDragDistance)
                dragged = true
        }
        onReleased: mouse => {
            if (dragged)
                capture.got(capture.actions.fromDrag(mouse.button, mouse.modifiers))
        }
        onClicked: mouse => {
            if (dragged)
                return
            once.input = capture.actions.fromMouse(mouse.button, mouse.modifiers, false)
            once.restart()
        }
        onDoubleClicked: mouse => {
            once.stop()
            capture.got(capture.actions.fromMouse(mouse.button, mouse.modifiers, true))
        }
        onWheel: wheel => capture.got(capture.actions.fromWheel(wheel.angleDelta.y || wheel.angleDelta.x, wheel.modifiers))
        Timer {
            id: once
            property string input: ""
            interval: Application.styleHints.mouseDoubleClickInterval
            onTriggered: capture.got(input)
        }
    }

    Column {
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 48)
        spacing: 16

        Text {
            width: parent.width
            text: qsTr("「%1」に割り当てる").arg(capture.actions.label(capture.action))
            color: Theme.ink
            font.pixelSize: Theme.titleSize
            wrapMode: Text.Wrap
        }
        Text {
            width: parent.width
            text: capture.pending
                  ? qsTr("%1 は「%2」で使っています。こちらに替えると、そちらからは外れます。")
                        .arg(capture.actions.describe(capture.pending))
                        .arg(capture.conflicts.map(id => capture.actions.label(id)).join(qsTr("」「")))
                  : capture.held ? qsTr("%1 … 離すと決まります。押したままマウスを押す・回すと、組み合わせになります。").arg(capture.actions.describe(capture.held))
                  : qsTr("使いたいキーを押すか、この画面でマウスを押す・回す・押したまま動かす。Ctrl・Shift・Alt・Win や、ほかのキーを押したままでも構いません。")
            color: Theme.sub
            font.pixelSize: Theme.textSize
            wrapMode: Text.Wrap
        }
        Row {
            spacing: Theme.gap
            FlatButton {
                visible: capture.pending
                text: qsTr("こちらに替える")
                framed: true
                onClicked: {
                    capture.actions.bind(capture.action, capture.pending, true)
                    capture.end(capture.pending)
                }
            }
            FlatButton {
                visible: capture.pending
                text: qsTr("ほかのを押す")
                onClicked: capture.begin(capture.action)
            }
            FlatButton {
                focusPolicy: Qt.NoFocus
                text: qsTr("やめる")
                onClicked: capture.end("")
            }
        }
    }
}
