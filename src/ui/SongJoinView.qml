pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn
import Lvxtn.Core

// 曲をつなぐ。並びの曲を段に置き、間を空けたり重ねたりして 1 つにする。時刻は、つないだ後の秒
Rectangle {
    id: view

    required property var joiner // SongJoiner
    required property Actions actions
    property real volume: 100
    property string output: "auto"
    property bool exclusive: false
    readonly property MpvPlayer player: sound.item as MpvPlayer
    signal run(string action)
    signal said(string text)
    signal failed(string reason)
    signal sounding
    signal done

    property real from: 0 // 見えている範囲
    property real to: 0
    property real cursor: 0
    property int chosen: 0 // 選んだ曲の id
    property var ghost: null // 引いている間の、置く所 { lane, at, what, gap }
    readonly property var clips: joiner.clips
    readonly property var clip: clips.find(c => c.id === chosen) ?? null
    readonly property bool wide: width >= 720
    property var saving: ({ format: "", bitrate: 0 })
    readonly property var formats: joiner.formats()
    readonly property var format: formats.find(f => f.id === (clips.length > 0 ? joiner.formatFor(saving) : saving.format)) ?? null

    // 鳴らしているファイルが、つないだ後のどこか。続きは先に渡しておく
    property real base: 0
    property real last: 0
    property var queued: null
    property var asked: null
    property real until: 0
    readonly property bool playing: player !== null && player.loaded && !player.paused && !player.ended

    function signed(value: real): string { return (value > 0 ? "+" : "") + value.toFixed(1) }
    function limit(t: real): real { return Math.max(0, Math.min(joiner.length, t)) }
    function look(a: real, size: real) {
        const span = Math.max(1, Math.min(joiner.length, size))
        from = Math.max(0, Math.min(joiner.length - span, a))
        to = from + span
    }
    function zoom(factor: real) {
        const at = over.hovered ? from + (to - from) * over.point.position.x / board.width
                 : cursor >= from && cursor <= to ? cursor : (from + to) / 2
        const size = Math.max(1, Math.min(joiner.length, (to - from) * factor))
        look(at - (at - from) * size / (to - from), size)
    }
    function stop() {
        asked = null
        until = 0
        joiner.stopPreparing()
        player?.pause()
    }
    function play(at: real, end: real) {
        at = limit(at)
        if (at >= joiner.length - 0.02)
            at = 0
        if (last > base && player?.loaded && !player.ended && at >= base && at < last - 0.05) {
            until = end
            player.seekTo(at - base)
            player.play()
            if (last < joiner.length - 0.01 && queued === null)
                joiner.prepare(last, true)
            return
        }
        last = base
        queued = null
        asked = { at, end }
        joiner.prepare(at)
    }
    function go(t: real) {
        cursor = limit(t)
        if (playing || asked)
            play(cursor, 0)
    }
    function hearJoin(at: real) {
        cursor = Math.max(0, at - 3)
        play(cursor, at + 3)
    }
    function act(action: string) {
        if (action === "cutting.close") {
            leave()
            return
        }
        if (!joiner.ready)
            return
        const needed = ["cutting.remove", "cutting.from", "cutting.to"]
        if (needed.includes(action) && !clip) {
            said(qsTr("先に、曲を押して選びます"))
            return
        }
        switch (action) {
        case "cutting.toggle":
            if (playing || asked)
                stop()
            else
                play(cursor, 0)
            break
        case "cutting.back": go(cursor - 2); break
        case "cutting.forward": go(cursor + 2); break
        case "cutting.from":
        case "cutting.to": {
            const into = cursor - clip.at + clip.from
            if (cursor <= clip.at || cursor >= clip.end) {
                said(qsTr("今の位置が、選んだ曲の中にありません"))
            } else if (action === "cutting.from") {
                cursor = clip.at
                joiner.set(chosen, "from", into)
            } else {
                joiner.set(chosen, "to", into)
            }
            break
        }
        case "cutting.remove": joiner.remove(chosen); break
        case "cutting.keep": said(qsTr("曲をつなぐ時は使いません")); break
        case "cutting.seam": {
            const joins = clips.filter(c => c.at > 0).map(c => c.at)
            if (joins.length === 0)
                said(qsTr("つなぎ目がありません"))
            else
                hearJoin(joins.reduce((a, b) => Math.abs(b - cursor) < Math.abs(a - cursor) ? b : a))
            break
        }
        case "cutting.undo": joiner.undo(); break
        case "cutting.redo": joiner.redo(); break
        case "cutting.zoomIn": zoom(1 / 1.5); break
        case "cutting.zoomOut": zoom(1.5); break
        case "cutting.whole": look(0, joiner.length); break
        case "cutting.viewBack": look(from - (to - from) / 8, to - from); break
        case "cutting.viewForward": look(from + (to - from) / 8, to - from); break
        case "cutting.save": joiner.save(saving); break
        }
    }
    function leave() {
        stop()
        joiner.close()
        done()
    }

    color: Theme.ground
    onVisibleChanged: {
        if (!visible) {
            asked = null
            queued = null
            last = base = 0
        }
    }
    Connections {
        target: view.joiner
        property real length: 0
        function onOpened() {
            view.stop()
            view.from = view.to = view.cursor = view.chosen = 0
            view.last = view.base = 0
            view.saving = { format: "", bitrate: 0 }
        }
        function onChanged() {
            if (view.playing || view.asked)
                view.stop()
            view.last = view.base // 前の形の音は、もう合っていない
            view.queued = null
            if (!view.joiner.ready)
                return
            const whole = view.from === 0 && view.to >= length - 0.001 // 全体を見ていたら、長さが変わっても全体
            length = view.joiner.length
            if (whole || view.to === 0)
                view.look(0, length)
            else
                view.look(view.from, view.to - view.from)
            view.cursor = view.limit(view.cursor)
        }
        function onPrepared(file, at, end, next) {
            if (!view.player)
                return
            if (next) {
                view.queued = { base: at, last: end }
                view.player.queuePath(file)
                return
            }
            if (!view.asked)
                return
            view.until = view.asked.end
            view.asked = null
            view.base = at
            view.last = end
            view.player.openPath(file)
            if (end < view.joiner.length - 0.01 && !(view.until > 0 && view.until < end))
                view.joiner.prepare(end, true)
        }
        function onSaved(path) { view.said(qsTr("書き出しました: %1").arg(path)) }
        function onFailed(reason) {
            view.asked = null
            view.failed(reason)
        }
    }
    Loader {
        id: sound
        active: view.visible
        sourceComponent: MusicPlayer {
            volume: view.volume
            Component.onCompleted: {
                setAudioDevice(view.output)
                setExclusive(view.exclusive)
            }
            onPausedChanged: view.sounding()
            onOpened: view.sounding()
            onFailed: reason => view.failed(reason)
            onAdvanced: {
                if (!view.queued)
                    return
                view.base = view.queued.base
                view.last = view.queued.last
                view.queued = null
                if (view.last < view.joiner.length - 0.01)
                    view.joiner.prepare(view.last, true)
            }
            onEndedChanged: {
                if (!ended || view.last <= view.base)
                    return
                if (view.last < view.joiner.length - 0.01)
                    view.play(view.last, view.until) // 続きが間に合わなかった
                else
                    view.cursor = view.joiner.length
            }
            onPositionChanged: {
                const at = view.base + position
                if (!view.playing || view.asked || scrub.pressed || at > view.last + 0.1)
                    return
                view.cursor = at
                if (view.until > 0 && at >= view.until)
                    view.stop()
                else if (at > view.to && view.to - view.from < view.joiner.length && !area.pressed)
                    view.look(at, view.to - view.from)
            }
        }
    }
    FileDialog {
        id: outFile
        title: qsTr("書き出す場所を選ぶ")
        fileMode: FileDialog.SaveFile
        onAccepted: view.joiner.save(view.saving, selectedFile)
    }
    FileDialog {
        id: addFiles
        title: qsTr("足す曲を選ぶ")
        fileMode: FileDialog.OpenFiles
        onAccepted: view.joiner.add(selectedFiles)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onClicked: view.done()
        onWheel: wheel => wheel.accepted = true
    }

    component Export: Flow {
        enabled: view.joiner.ready
        spacing: 8
        FlatButton {
            text: view.joiner.saving ? qsTr("書き出しています %1%").arg(Math.floor(view.joiner.progress * 100)) : qsTr("別名で書き出す")
            enabled: !view.joiner.saving
            framed: true
            onClicked: view.run("cutting.save")
        }
        FlatButton { visible: view.joiner.saving; text: qsTr("やめる"); onClicked: view.joiner.stopSaving() }
        FlatButton {
            visible: !view.joiner.saving
            text: qsTr("場所を選んで書き出す")
            onClicked: {
                outFile.selectedFile = view.joiner.suggested(view.saving)
                outFile.open()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle { // 見出し
            Layout.fillWidth: true
            implicitHeight: titleRow.implicitHeight + 20
            color: Theme.surface
            RowLayout {
                id: titleRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 16
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("曲をつなぐ")
                        color: Theme.ink
                        font.pixelSize: Theme.titleSize
                        elide: Text.ElideRight
                        Accessible.role: Accessible.Heading
                    }
                    Text {
                        Layout.fillWidth: true
                        text: view.joiner.name || qsTr("今のプレイリスト")
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.textSize
                        elide: Text.ElideRight
                    }
                }
                Export { visible: view.wide }
                FlatButton {
                    text: qsTr("曲をつなぐのを終える")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: view.run("cutting.close")
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            Layout.topMargin: 8
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    text: qsTr("並び")
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                    font.weight: Font.DemiBold
                    Accessible.role: Accessible.Heading
                }
                Note {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    text: view.joiner.left > 0 ? qsTr("曲を読んでいます。あと %1 曲").arg(view.joiner.left)
                        : qsTr("%1 曲　出来上がり %2").arg(view.clips.length).arg(Theme.fineClock(view.joiner.length))
                }
                FlatButton { text: qsTr("拡大"); onClicked: view.run("cutting.zoomIn") }
                FlatButton { text: qsTr("縮小"); onClicked: view.run("cutting.zoomOut") }
                FlatButton { text: qsTr("全体"); onClicked: view.run("cutting.whole") }
            }
            Item {
                id: box
                readonly property int rows: Math.min(4, view.joiner.lanes + 1)
                readonly property real laneHeight: Math.max(44, Math.min(84, (view.height * 0.4 - 42) / rows))
                Layout.fillWidth: true
                Layout.preferredHeight: 42 + laneHeight * rows

                Item {
                    id: board
                    function at(t: real): real { return (t - view.from) / Math.max(0.001, view.to - view.from) * width }
                    y: 28
                    width: parent.width
                    height: box.laneHeight * box.rows
                    clip: true

                    Repeater { // 段
                        model: box.rows
                        delegate: Rectangle {
                            id: lane
                            required property int index
                            y: index * box.laneHeight
                            width: board.width
                            height: box.laneHeight - 2
                            color: Theme.surface
                            Note {
                                anchors.centerIn: parent
                                visible: lane.index >= view.joiner.lanes && view.joiner.ready
                                text: qsTr("曲をここへ引くと、上の段と重ねて鳴ります")
                            }
                        }
                    }
                    Repeater { // 曲
                        model: view.clips
                        delegate: Rectangle {
                            id: block
                            required property var modelData
                            readonly property bool here: modelData.id === view.chosen
                            readonly property real blockX: board.at(modelData.at)
                            readonly property real blockEnd: board.at(modelData.end)
                            visible: blockEnd > 0 && blockX < board.width
                            x: Math.max(-2, blockX)
                            y: modelData.lane * box.laneHeight
                            width: Math.max(2, Math.min(board.width + 2, blockEnd) - x)
                            height: box.laneHeight - 2
                            color: here ? Theme.chosen : Theme.raised
                            border.width: 1
                            border.color: here ? Theme.ink : Theme.sub
                            opacity: here && view.ghost ? 0.4 : 1
                            Accessible.role: Accessible.ListItem
                            Accessible.name: modelData.title
                            Text {
                                x: 6
                                y: 3
                                width: parent.width - 10
                                visible: width > 16
                                text: block.modelData.title
                                textFormat: Text.PlainText
                                color: Theme.ink
                                font.pixelSize: Theme.smallSize
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Repeater { // 空白と、重なり
                        model: view.clips.filter(c => c.gap !== 0)
                        delegate: Rectangle {
                            id: gap
                            required property var modelData
                            readonly property bool blank: modelData.gap > 0
                            x: board.at(blank ? modelData.at - modelData.gap : modelData.at)
                            y: modelData.lane * box.laneHeight + (blank ? 0 : box.laneHeight - 8)
                            width: board.at(modelData.at + Math.abs(modelData.gap)) - board.at(modelData.at)
                            height: blank ? box.laneHeight - 2 : 6
                            color: blank ? "transparent" : Theme.ink
                            Note {
                                anchors.centerIn: parent
                                visible: gap.blank && implicitWidth < gap.width - 6
                                text: qsTr("空白 %1 秒").arg(gap.modelData.gap.toFixed(1))
                                wrapMode: Text.NoWrap
                            }
                        }
                    }
                    JoinWaves {
                        anchors.fill: parent
                        joiner: view.joiner
                        from: view.from
                        to: view.to
                        laneHeight: box.laneHeight
                        headRoom: 20
                        ink: Theme.sub
                    }
                    Rectangle { // 引いている曲の、置く所
                        visible: view.ghost !== null
                        x: view.ghost ? board.at(view.ghost.at) : 0
                        y: view.ghost ? view.ghost.lane * box.laneHeight : 0
                        width: view.clip ? board.at(view.clip.end) - board.at(view.clip.at) : 0
                        height: box.laneHeight - 2
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.ink
                        Rectangle {
                            x: Math.max(2, 2 - parent.x)
                            y: 2
                            width: told.implicitWidth + 12
                            height: 22
                            color: Theme.ink
                            Text {
                                id: told
                                anchors.centerIn: parent
                                text: !view.ghost ? ""
                                    : view.ghost.what === "lane" ? qsTr("段 %1 へ").arg(view.ghost.lane + 1)
                                    : view.ghost.what === "order" ? qsTr("順番を変える")
                                    : view.ghost.gap > 0 ? qsTr("空白 %1 秒").arg(view.ghost.gap.toFixed(1))
                                    : view.ghost.gap < 0 ? qsTr("%1 秒重ねる").arg((-view.ghost.gap).toFixed(1))
                                    : qsTr("続けて鳴らす")
                                color: Theme.ground
                                font.pixelSize: Theme.smallSize
                                font.features: { "tnum": 1 }
                            }
                        }
                    }
                }
                HoverHandler { id: over; target: board }
                MouseArea {
                    id: area
                    property real pressedX: 0
                    property real pressedY: 0
                    property var held: null // つかんだ曲
                    property real turned: 0
                    function time(x: real): real { return view.limit(view.from + (view.to - view.from) * x / width) }
                    function under(x: real, y: real): var {
                        const t = view.from + (view.to - view.from) * x / width
                        const lane = Math.floor(y / box.laneHeight)
                        // 重なっている所では、後ろの曲
                        return view.clips.filter(c => c.lane === lane && c.at <= t && t < c.end).pop() ?? null
                    }
                    function roll(wheel: var) {
                        turned += wheel.angleDelta.y || wheel.angleDelta.x
                        while (Math.abs(turned) >= 120) {
                            const action = view.actions.lookup(Actions.SongEditing, view.actions.fromWheel(turned, wheel.modifiers))
                            if (action.startsWith("cutting."))
                                view.act(action)
                            turned -= Math.sign(turned) * 120
                        }
                    }
                    anchors.fill: board
                    enabled: view.joiner.ready
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: view.ghost ? Qt.ClosedHandCursor : under(mouseX, mouseY) ? Qt.OpenHandCursor : Qt.ArrowCursor
                    onPressed: mouse => {
                        view.done()
                        pressedX = mouse.x
                        pressedY = mouse.y
                        held = under(mouse.x, mouse.y)
                        view.chosen = held ? held.id : 0
                    }
                    onPositionChanged: mouse => {
                        if (!pressed || !held || (!view.ghost && Math.hypot(mouse.x - pressedX, mouse.y - pressedY) < 6))
                            return
                        const second = (view.to - view.from) / width
                        const lane = Math.max(0, Math.min(box.rows - 1, Math.floor(mouse.y / box.laneHeight)))
                        const at = Math.max(0, held.at + (mouse.x - pressedX) * second)
                        const told = view.joiner.moving(held.id, lane, at, second * 8)
                        view.ghost = { lane, at, what: told.what, gap: told.gap, snap: second * 8 }
                    }
                    onReleased: mouse => {
                        const put = view.ghost
                        view.ghost = null
                        if (put)
                            view.joiner.move(held.id, put.lane, put.at, put.snap)
                        else
                            view.go(time(mouse.x))
                    }
                    onCanceled: view.ghost = null
                    onWheel: wheel => area.roll(wheel)
                }
                Item {
                    id: ticks
                    width: parent.width
                    height: 28
                    readonly property int count: Math.max(2, Math.floor(width / 120))
                    Repeater {
                        model: view.joiner.ready ? ticks.count : 0
                        delegate: Item {
                            id: tick
                            required property int index
                            x: index * ticks.width / ticks.count
                            height: ticks.height
                            Rectangle { y: ticks.height - height; width: 1; height: 8; color: Theme.sub }
                            Note { x: 5; y: 6; text: Theme.fineClock(view.from + (view.to - view.from) * tick.index / ticks.count) }
                        }
                    }
                }
                Item { // 再生ヘッド
                    id: head
                    readonly property real headX: board.at(view.cursor)
                    visible: view.joiner.ready && headX >= -0.5 && headX <= board.width + 0.5
                    x: headX
                    height: board.y + board.height
                    Rectangle { x: -1; y: flag.height; width: 2; height: parent.height - y; color: Theme.accent }
                    Rectangle {
                        id: flag
                        x: Math.max(-head.headX, Math.min(board.width - head.headX - width, -width / 2))
                        width: now.implicitWidth + 12
                        height: 24
                        color: Theme.accent
                        Text {
                            id: now
                            anchors.centerIn: parent
                            text: Theme.fineClock(view.cursor)
                            color: Theme.ground
                            font.pixelSize: Theme.smallSize
                            font.weight: Font.DemiBold
                            font.features: { "tnum": 1 }
                        }
                    }
                }
                MouseArea {
                    id: scrub
                    property bool wasPlaying: false
                    anchors.fill: ticks
                    enabled: view.joiner.ready
                    preventStealing: true
                    cursorShape: Qt.SizeHorCursor
                    Accessible.role: Accessible.Slider
                    Accessible.name: qsTr("今の位置")
                    onPressed: mouse => {
                        view.done()
                        wasPlaying = view.playing || view.asked !== null
                        view.stop()
                        view.cursor = area.time(mouse.x)
                    }
                    onPositionChanged: mouse => view.cursor = area.time(mouse.x)
                    onReleased: {
                        if (wasPlaying)
                            view.play(view.cursor, 0)
                    }
                    onWheel: wheel => area.roll(wheel)
                }
                ScrollBar {
                    id: bar
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    orientation: Qt.Horizontal
                    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                    height: 14
                    size: view.joiner.length > 0 ? (view.to - view.from) / view.joiner.length : 1
                    onPositionChanged: {
                        if (pressed)
                            view.look(position * view.joiner.length, view.to - view.from)
                    }
                    Binding on position {
                        when: !bar.pressed
                        value: view.joiner.length > 0 ? view.from / view.joiner.length : 0
                        restoreMode: Binding.RestoreNone
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                enabled: view.joiner.ready
                spacing: 8
                FlatButton {
                    text: view.asked ? qsTr("用意しています") : view.playing ? qsTr("止める") : qsTr("再生")
                    framed: true
                    onClicked: view.run("cutting.toggle")
                }
                FlatButton { text: qsTr("曲を足す"); onClicked: addFiles.open() }
                FlatButton { text: qsTr("1 つ戻す"); enabled: view.joiner.canUndo; onClicked: view.run("cutting.undo") }
                FlatButton { text: qsTr("やり直す"); enabled: view.joiner.canRedo; onClicked: view.run("cutting.redo") }
                FlatButton { text: qsTr("全部戻す"); enabled: view.joiner.touched; onClicked: view.joiner.reset() }
                Export { visible: !view.wide }
            }

            Flickable {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 8
                contentHeight: body.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                GridLayout {
                    id: body
                    width: scroll.width - 14
                    columns: view.wide ? 2 : 1
                    columnSpacing: 32
                    rowSpacing: 24
                    enabled: view.joiner.ready
                    uniformCellWidths: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        PaneHeading { text: view.clip ? qsTr("選んだ曲: %1").arg(view.clip.title) : qsTr("選んだ曲") }
                        Note {
                            Layout.fillWidth: true
                            visible: view.clip === null
                            text: qsTr("上の曲を押すと選べます。左右に引くと間と順番、上下に引くと段が変わります。")
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            visible: view.clip !== null
                            columns: view.width < 420 ? 1 : 2
                            columnSpacing: 16
                            rowSpacing: 4

                            Note { text: view.clip?.first ? qsTr("始まるまで") : qsTr("前の曲との間") }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                TimeField {
                                    seconds: view.clip?.gap ?? 0
                                    negative: true
                                    Accessible.name: qsTr("前の曲との間")
                                    onWritten: t => view.joiner.set(view.chosen, "gap", t)
                                    onFinished: view.done()
                                }
                                Note {
                                    readonly property real gap: view.clip?.gap ?? 0
                                    height: Theme.target
                                    verticalAlignment: Text.AlignVCenter
                                    text: gap > 0 ? qsTr("空白 %1 秒").arg(gap.toFixed(1)) : gap < 0 ? qsTr("%1 秒重ねる").arg((-gap).toFixed(1))
                                        : view.clip?.first ? qsTr("すぐ始まる") : qsTr("続けて鳴らす。-3 なら 3 秒重ねる")
                                }
                            }
                            Note { text: qsTr("使う所") }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                TimeField {
                                    seconds: view.clip?.from ?? 0
                                    Accessible.name: qsTr("使う所の始め")
                                    onWritten: t => view.joiner.set(view.chosen, "from", t)
                                    onFinished: view.done()
                                }
                                Note { text: "〜"; height: Theme.target; verticalAlignment: Text.AlignVCenter }
                                TimeField {
                                    seconds: view.clip?.to ?? 0
                                    Accessible.name: qsTr("使う所の終わり")
                                    onWritten: t => view.joiner.set(view.chosen, "to", t)
                                    onFinished: view.done()
                                }
                            }
                            Note { text: qsTr("音量") }
                            RowLayout {
                                Amount { from: -20; to: 20; stepSize: 0.5; current: view.clip?.gain ?? 0; Accessible.name: qsTr("音量"); onMoved: view.joiner.set(view.chosen, "gain", value) }
                                Note { text: view.clip?.gain ? qsTr("%1 dB").arg(view.signed(view.clip.gain)) : qsTr("元のまま") }
                            }
                            Note { text: qsTr("始めを徐々に大きく") }
                            RowLayout {
                                Amount { from: 0; to: 10; stepSize: 0.1; current: view.clip?.fadeIn ?? 0; Accessible.name: qsTr("始めを徐々に大きく"); onMoved: view.joiner.set(view.chosen, "fadeIn", value) }
                                Note { text: view.clip?.fadeIn ? qsTr("%1 秒").arg(view.clip.fadeIn.toFixed(1)) : qsTr("なし") }
                            }
                            Note { text: qsTr("終わりを徐々に小さく") }
                            RowLayout {
                                Amount { from: 0; to: 10; stepSize: 0.1; current: view.clip?.fadeOut ?? 0; Accessible.name: qsTr("終わりを徐々に小さく"); onMoved: view.joiner.set(view.chosen, "fadeOut", value) }
                                Note { text: view.clip?.fadeOut ? qsTr("%1 秒").arg(view.clip.fadeOut.toFixed(1)) : qsTr("なし") }
                            }
                            Note { text: qsTr("段") }
                            Choice {
                                implicitWidth: 104
                                Accessible.name: qsTr("段")
                                options: [0, 1, 2, 3].map(n => ({ value: n, label: qsTr("段 %1").arg(n + 1) }))
                                current: view.clip?.lane ?? 0
                                onPicked: value => view.joiner.move(view.chosen, value, view.clip.at)
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            visible: view.clip !== null
                            spacing: 8
                            FlatButton { text: qsTr("順番を前へ"); onClicked: view.joiner.swap(view.chosen, -1) }
                            FlatButton { text: qsTr("順番を後ろへ"); onClicked: view.joiner.swap(view.chosen, 1) }
                            FlatButton { text: qsTr("つなぎ目を聴く"); enabled: (view.clip?.at ?? 0) > 0; onClicked: view.hearJoin(view.clip.at) }
                            FlatButton { text: qsTr("外す"); onClicked: view.run("cutting.remove") }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        PaneHeading { text: qsTr("全部の曲") }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: view.width < 420 ? 1 : 2
                            columnSpacing: 16
                            rowSpacing: 4

                            Note { text: qsTr("段 1 の曲の間") }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Repeater {
                                    model: [{ gap: -3, label: qsTr("3 秒重ねる") }, { gap: 0, label: qsTr("続ける") }, { gap: 2, label: qsTr("2 秒空ける") }]
                                    delegate: FlatButton {
                                        required property var modelData
                                        text: modelData.label
                                        onClicked: view.joiner.setGaps(modelData.gap)
                                    }
                                }
                                TimeField {
                                    readonly property var gaps: view.clips.filter(c => c.lane === 0 && !c.first).map(c => c.gap)
                                    seconds: gaps[0] ?? 0
                                    negative: true
                                    Accessible.name: qsTr("段 1 の曲の間")
                                    onWritten: t => view.joiner.setGaps(t)
                                    onFinished: view.done()
                                }
                            }
                            CheckRow {
                                Layout.columnSpan: parent.columns
                                Layout.fillWidth: true
                                text: view.joiner.even ? qsTr("曲の音量を揃える（%1 dB）").arg(view.joiner.evenAt.toFixed(1)) : qsTr("曲の音量を揃える")
                                checked: view.joiner.even
                                onClicked: {
                                    view.joiner.setEven(checked, view.joiner.evenAt)
                                    checked = Qt.binding(() => view.joiner.even)
                                }
                            }
                            Amount {
                                Layout.columnSpan: parent.columns
                                Layout.leftMargin: 28
                                visible: view.joiner.even
                                from: -30; to: -6; stepSize: 0.5
                                current: view.joiner.evenAt
                                Accessible.name: qsTr("揃える大きさ")
                                onMoved: view.joiner.setEven(true, value)
                            }
                        }

                        PaneHeading { Layout.topMargin: 12; text: qsTr("書き出す形") }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Choice {
                                implicitWidth: 180
                                Accessible.name: qsTr("形式")
                                options: [{ value: "", label: view.clips.length > 0 ? qsTr("元と同じ（%1）").arg(view.formats.find(f => f.id === view.joiner.formatFor({}))?.label ?? "") : qsTr("元と同じ") }]
                                         .concat(view.formats.map(f => ({ value: f.id, label: f.label })))
                                current: view.saving.format
                                onPicked: value => view.saving = { format: value, bitrate: 0 }
                            }
                            Choice {
                                visible: view.format !== null && !view.format.lossless
                                implicitWidth: 220
                                Accessible.name: qsTr("音質")
                                options: [{ value: 0, label: qsTr("元に合わせる（%1 kbps）").arg(view.clips.length > 0 ? view.joiner.bitrateFor({ format: view.saving.format, bitrate: 0 }) : 0) }]
                                         .concat((view.format?.bitrates ?? []).map(r => ({ value: r, label: r + " kbps" })))
                                current: view.saving.bitrate
                                onPicked: value => view.saving = { format: view.saving.format, bitrate: value }
                            }
                        }
                        Note {
                            readonly property real rate: view.clips.length > 0 ? view.joiner.bitrateFor(view.saving) : 0
                            Layout.fillWidth: true
                            visible: rate > 0
                            text: qsTr("元の合計 %1 MB → およそ %2 MB").arg((view.joiner.originalSize() / 1e6).toFixed(1))
                                  .arg((rate * view.joiner.length / 8000).toFixed(1))
                        }
                        Note { Layout.fillWidth: true; text: qsTr("別名で書き出し、元のファイルは変えません") }
                    }
                }
            }
        }
    }
}
