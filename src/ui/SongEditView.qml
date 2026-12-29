pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn
import Lvxtn.Core

// 曲を編集する。波形を引いて選び、消すか残す。鳴らすのは、いつも出来上がりの音
Rectangle {
    id: view

    required property var editor // SongEditor
    required property Actions actions
    property string title: ""
    property real volume: 100
    property string output: "auto"
    property bool exclusive: false
    readonly property MpvPlayer player: sound.item as MpvPlayer
    signal run(string action)
    signal said(string text)
    signal failed(string reason)
    signal sounding // 鳴り始めた・止まった
    signal done     // 数字の欄を離れて、キー操作を画面へ戻す

    // すべて元の曲の秒
    property real from: 0   // 見えている範囲
    property real to: 0
    property real cursor: 0
    property real start: 0  // 選んだ所。同じなら、選んでいない
    property real end: 0
    readonly property bool chosen: end > start
    readonly property bool wide: width >= 720
    readonly property var options: editor.options
    property var saving: editor.saveOptions()
    readonly property var formats: editor.formats()
    readonly property var format: formats.find(f => f.id === (editor.ready ? editor.formatFor(saving) : saving.format)) ?? null
    readonly property bool playing: player !== null && player.loaded && !player.paused && !player.ended
    property var asked: null // 用意できたら鳴らす所 { at, until }。出来上がりの秒
    property real until: 0   // ここまで鳴らしたら止める
    property string heard: "" // 鳴らしているファイル

    function clock(t: real): string {
        const cent = Math.round(Math.max(0, t) * 100)
        const minutes = Math.floor(cent / 6000)
        return minutes + ":" + String(Math.floor(cent % 6000 / 100)).padStart(2, "0") + "." + String(cent % 100).padStart(2, "0")
    }
    // 「1:02.5」「62.5」。読めなければ -1
    function parse(text: string): real {
        const parts = text.trim().replace("：", ":").split(":")
        if (parts.length > 3 || parts.some(p => !/^\d+(\.\d*)?$/.test(p)))
            return -1
        return parts.reduce((sum, p) => sum * 60 + Number(p), 0)
    }
    function limit(t: real): real { return Math.max(0, Math.min(editor.length, t)) }
    function choose(a: real, b: real) {
        start = limit(Math.min(a, b))
        end = limit(Math.max(a, b))
    }
    function look(a: real, size: real) {
        const span = Math.max(0.02, Math.min(editor.length, size))
        from = Math.max(0, Math.min(editor.length - span, a))
        to = from + span
    }
    function zoom(factor: real) {
        const at = over.hovered ? from + (to - from) * over.point.position.x / waves.width
                 : cursor >= from && cursor <= to ? cursor : (from + to) / 2
        const size = Math.max(0.02, Math.min(editor.length, (to - from) * factor))
        look(at - (at - from) * size / (to - from), size)
    }
    function stop() {
        asked = null
        until = 0
        player?.pause()
    }
    function play(at: real, last: real) {
        asked = { at: Math.max(0, at), until: last }
        editor.prepare()
    }
    function go(t: real) {
        cursor = limit(t)
        if (playing || asked)
            play(editor.toResult(cursor), 0)
    }
    function hearSeam(cut: var) {
        cursor = cut.to
        play(cut.at - 3, Math.min(editor.resultLength, cut.at + 3))
    }
    function act(action: string) {
        if (action === "cutting.close") {
            leave()
            return
        }
        if (!editor.ready)
            return
        switch (action) {
        case "cutting.toggle":
            if (playing || asked)
                stop()
            else
                play(editor.toResult(cursor) >= editor.resultLength - 0.05 ? 0 : editor.toResult(cursor), 0)
            break
        case "cutting.back": go(editor.toOriginal(editor.toResult(cursor) - 2)); break
        case "cutting.forward": go(editor.toOriginal(editor.toResult(cursor) + 2)); break
        case "cutting.from": choose(cursor, end > cursor ? end : editor.length); break
        case "cutting.to": choose(start < cursor ? start : 0, cursor); break
        case "cutting.remove":
        case "cutting.keep":
            if (!chosen) {
                said(qsTr("先に、波形を引いて選びます"))
                break
            }
            if (action === "cutting.remove") {
                editor.remove(start, end)
                cursor = end
            } else if (editor.keep(start, end)) {
                cursor = start
            } else {
                said(qsTr("ここは、もう残っています"))
            }
            start = end = 0
            break
        case "cutting.seam": {
            // 今の位置に一番近いつなぎ目
            const seams = editor.cuts.filter(c => c.joined)
            if (seams.length === 0) {
                said(qsTr("つなぎ目がありません"))
                break
            }
            const gap = c => cursor < c.from ? c.from - cursor : cursor > c.to ? cursor - c.to : 0
            hearSeam(seams.reduce((a, b) => gap(b) < gap(a) ? b : a))
            break
        }
        case "cutting.undo": editor.undo(); break
        case "cutting.redo": editor.redo(); break
        case "cutting.zoomIn": zoom(1 / 1.5); break
        case "cutting.zoomOut": zoom(1.5); break
        case "cutting.whole": look(0, editor.length); break
        case "cutting.viewBack": look(from - (to - from) / 8, to - from); break
        case "cutting.viewForward": look(from + (to - from) / 8, to - from); break
        case "cutting.save": editor.save(saving); break
        }
    }
    function leave() {
        stop()
        editor.close()
        done()
    }

    color: Theme.ground
    onVisibleChanged: {
        if (!visible) {
            asked = null
            heard = ""
        }
    }
    Connections {
        target: view.editor
        function onOpened() {
            view.from = view.to = view.cursor = view.start = view.end = 0
            view.stop()
            view.heard = ""
            view.saving = view.editor.saveOptions()
        }
        function onChanged() {
            if (view.editor.ready && view.to === 0)
                view.look(0, view.editor.length)
            // 前の形の音は、もう合っていない
            if ((view.playing || view.asked) && view.editor.previewFile !== view.heard)
                view.stop()
        }
        function onPrepared() {
            if (!view.asked || !view.player)
                return
            const { at, until } = view.asked
            view.asked = null
            view.until = 0
            if (view.heard === view.editor.previewFile && view.player.loaded) {
                view.player.seekTo(at)
                view.player.play()
            } else {
                view.heard = view.editor.previewFile
                view.player.openPath(view.heard, false, 0, at)
            }
            view.until = until
        }
        function onSaved(path) { view.said(qsTr("書き出しました: %1").arg(path)) }
        function onFailed(reason) {
            view.asked = null
            view.failed(reason)
        }
    }
    // 編集している間だけ持つ。音楽のタブの曲とは別のもの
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
            onEndedChanged: {
                if (ended)
                    view.cursor = view.editor.length
            }
            onPositionChanged: {
                if (!view.playing || scrub.pressed || view.heard !== view.editor.previewFile)
                    return
                view.cursor = view.editor.toOriginal(position)
                if (view.until > 0 && position >= view.until)
                    view.stop()
                else if (view.cursor > view.to && view.to - view.from < view.editor.length && !area.pressed)
                    view.look(view.cursor, view.to - view.from)
            }
        }
    }
    FileDialog {
        id: place
        title: qsTr("書き出す場所を選ぶ")
        fileMode: FileDialog.SaveFile
        onAccepted: view.editor.save(view.saving, selectedFile)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onClicked: view.done()
        onWheel: wheel => wheel.accepted = true
    }

    component Note: Text {
        color: Theme.sub
        font.pixelSize: Theme.smallSize
        font.features: { "tnum": 1 }
        wrapMode: Text.Wrap
    }
    component TimeField: Field {
        id: time
        property real seconds: 0
        signal written(real seconds)
        implicitWidth: 104
        text: view.clock(seconds)
        onEditingFinished: {
            const value = view.parse(text)
            if (value >= 0 && text !== view.clock(seconds))
                written(value)
            text = Qt.binding(() => view.clock(time.seconds))
            view.done()
        }
    }
    component Amount: Slider {
        id: amount
        property string unit: ""
        property int digits: 1
        property real current: 0
        implicitWidth: 180
        implicitHeight: Theme.target
        focusPolicy: Qt.TabFocus
        Binding on value {
            when: !amount.pressed
            value: amount.current
            restoreMode: Binding.RestoreNone
        }
        background: Rectangle {
            y: (amount.height - height) / 2
            width: amount.width
            height: 3
            color: Theme.line
        }
        handle: Rectangle {
            x: amount.visualPosition * (amount.width - width)
            y: (amount.height - height) / 2
            width: 12
            height: 12
            radius: 6
            color: Theme.ink
            border.width: amount.visualFocus ? 2 : 0
            border.color: Theme.accent
        }
    }

    component Heading: ColumnLayout {
        property alias text: words.text
        Layout.fillWidth: true
        spacing: 6
        Text {
            id: words
            Layout.fillWidth: true
            color: Theme.ink
            font.pixelSize: Theme.textSize
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    }
    component Export: Flow {
        enabled: view.editor.ready
        spacing: 8
        FlatButton {
            text: view.editor.saving ? qsTr("書き出しています %1%").arg(Math.floor(view.editor.progress * 100)) : qsTr("別名で書き出す")
            enabled: !view.editor.saving
            framed: true
            onClicked: view.run("cutting.save")
        }
        FlatButton { visible: view.editor.saving; text: qsTr("やめる"); onClicked: view.editor.stopSaving() }
        FlatButton {
            visible: !view.editor.saving
            text: qsTr("場所を選んで書き出す")
            onClicked: {
                place.selectedFile = view.editor.suggested(view.saving)
                place.open()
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
                        text: qsTr("曲を編集")
                        color: Theme.ink
                        font.pixelSize: Theme.titleSize
                        elide: Text.ElideRight
                        Accessible.role: Accessible.Heading
                    }
                    Text {
                        Layout.fillWidth: true
                        text: view.title
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.textSize
                        elide: Text.ElideRight
                    }
                }
                Export { visible: view.wide }
                FlatButton {
                    text: qsTr("曲の編集を終える")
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
                    text: qsTr("波形")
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
                    text: !view.editor.ready ? qsTr("曲を読んでいます")
                        : view.editor.cuts.length > 0 && !view.wide ? view.clock(view.editor.length) + " → " + view.clock(view.editor.resultLength)
                        : view.editor.cuts.length > 0 ? qsTr("元の長さ %1 → 出来上がり %2").arg(view.clock(view.editor.length)).arg(view.clock(view.editor.resultLength))
                        : qsTr("長さ %1　引いて選びます").arg(view.clock(view.editor.length))
                }
                FlatButton { text: qsTr("拡大"); onClicked: view.run("cutting.zoomIn") }
                FlatButton { text: qsTr("縮小"); onClicked: view.run("cutting.zoomOut") }
                FlatButton { text: qsTr("全体"); onClicked: view.run("cutting.whole") }
            }
            Item {
                id: waveBox
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(96, Math.min(240, view.height * 0.3))

                Rectangle { anchors.fill: waves; color: Theme.surface }
                Rectangle {
                    visible: view.chosen
                    y: waves.y
                    x: Math.max(0, waves.at(view.start))
                    width: Math.min(waves.width, waves.at(view.end)) - x
                    height: waves.height
                    color: Theme.chosen
                }
                WaveView {
                    id: waves
                    function at(t: real): real { return (t - view.from) / (view.to - view.from) * width }
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: ticks.bottom
                    anchors.bottom: bar.top
                    editor: view.editor
                    from: view.from
                    to: view.to
                    ink: Theme.ink
                    faint: Theme.line
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("曲の波形")
                }
                Repeater { // つなぎ目
                    model: view.editor.cuts.filter(c => c.joined)
                    delegate: Rectangle {
                        required property var modelData
                        readonly property real seamX: waves.at(modelData.to)
                        visible: seamX >= 0 && seamX <= waves.width
                        x: seamX
                        y: waves.y
                        width: 1
                        height: waves.height
                        color: Theme.sub
                    }
                }
                HoverHandler { id: over; target: waves }
                MouseArea {
                    id: area
                    property real pressedAt: 0
                    property real fixed: 0 // 引いている時に、動かない側
                    property bool drawing: false
                    function time(x: real): real { return view.limit(view.from + (view.to - view.from) * x / width) }
                    anchors.fill: waves
                    enabled: view.editor.ready
                    cursorShape: view.chosen && (Math.abs(waves.at(view.start) - mouseX) < 6 || Math.abs(waves.at(view.end) - mouseX) < 6)
                                 ? Qt.SizeHorCursor : Qt.IBeamCursor
                    hoverEnabled: true
                    preventStealing: true
                    onPressed: mouse => {
                        view.done()
                        pressedAt = mouse.x
                        drawing = false
                        const nearStart = view.chosen && Math.abs(waves.at(view.start) - mouse.x) < 6
                        const nearEnd = view.chosen && Math.abs(waves.at(view.end) - mouse.x) < 6
                        // 選んだ所の端をつかんだら、そちらだけ動かす
                        fixed = nearEnd ? view.start : nearStart ? view.end : time(mouse.x)
                        drawing = nearStart || nearEnd
                    }
                    onPositionChanged: mouse => {
                        if (!pressed || (!drawing && Math.abs(mouse.x - pressedAt) < 4))
                            return
                        drawing = true
                        view.choose(fixed, time(mouse.x))
                    }
                    onClicked: mouse => {
                        if (drawing)
                            return
                        view.start = view.end = 0
                        view.go(time(mouse.x))
                    }
                    property real turned: 0
                    onWheel: wheel => area.roll(wheel)
                    function roll(wheel: var) {
                        turned += wheel.angleDelta.y || wheel.angleDelta.x
                        while (Math.abs(turned) >= 120) {
                            const action = view.actions.lookup(Actions.SongEditing, view.actions.fromWheel(turned, wheel.modifiers))
                            if (action.startsWith("cutting."))
                                view.act(action)
                            turned -= Math.sign(turned) * 120
                        }
                    }
                }
                Item {
                    id: ticks
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 28
                    readonly property int count: Math.max(2, Math.floor(width / 120))
                    Repeater {
                        model: view.editor.ready ? ticks.count : 0
                        delegate: Item {
                            id: tick
                            required property int index
                            x: index * ticks.width / ticks.count
                            height: ticks.height
                            Rectangle { y: ticks.height - height; width: 1; height: 8; color: Theme.sub }
                            Note { x: 5; y: 6; text: view.clock(view.from + (view.to - view.from) * tick.index / ticks.count) }
                        }
                    }
                }
                Item { // 再生ヘッド
                    id: head
                    readonly property real headX: waves.at(view.cursor)
                    visible: view.editor.ready && headX >= -0.5 && headX <= waves.width + 0.5
                    x: headX
                    height: waves.y + waves.height
                    Rectangle {
                        x: -1
                        y: flag.height
                        width: 2
                        height: parent.height - y
                        color: Theme.accent
                    }
                    Rectangle {
                        id: flag
                        x: Math.max(-head.headX, Math.min(waves.width - head.headX - width, -width / 2))
                        width: now.implicitWidth + 12
                        height: 24
                        color: Theme.accent
                        Text {
                            id: now
                            anchors.centerIn: parent
                            text: view.clock(view.cursor)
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
                    enabled: view.editor.ready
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
                            view.play(view.editor.toResult(view.cursor), 0)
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
                    size: view.editor.length > 0 ? (view.to - view.from) / view.editor.length : 1
                    onPositionChanged: {
                        if (pressed)
                            view.look(position * view.editor.length, view.to - view.from)
                    }
                    Binding on position {
                        when: !bar.pressed
                        value: view.editor.length > 0 ? view.from / view.editor.length : 0
                        restoreMode: Binding.RestoreNone
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                enabled: view.editor.ready
                spacing: 8
                FlatButton {
                    text: view.asked ? qsTr("用意しています") : view.playing ? qsTr("止める") : qsTr("再生")
                    framed: true
                    onClicked: view.run("cutting.toggle")
                }
                FlatButton { text: qsTr("1 つ戻す"); enabled: view.editor.canUndo; onClicked: view.run("cutting.undo") }
                FlatButton { text: qsTr("やり直す"); enabled: view.editor.canRedo; onClicked: view.run("cutting.redo") }
                FlatButton { text: qsTr("全部戻す"); enabled: view.editor.touched; onClicked: view.editor.reset() }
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
                    enabled: view.editor.ready
                    uniformCellWidths: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        Heading { text: qsTr("選んだ所") }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            TimeField {
                                seconds: view.start
                                Accessible.name: qsTr("選んだ所の始め")
                                onWritten: t => view.choose(t, view.end > t ? view.end : view.editor.length)
                            }
                            Note { text: "〜"; height: Theme.target; verticalAlignment: Text.AlignVCenter }
                            TimeField {
                                seconds: view.end
                                Accessible.name: qsTr("選んだ所の終わり")
                                onWritten: t => view.choose(Math.min(view.start, t), t)
                            }
                            Note {
                                visible: view.chosen
                                text: qsTr("%1 秒").arg((view.end - view.start).toFixed(2))
                                height: Theme.target
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            FlatButton { text: qsTr("ここを消す"); enabled: view.chosen; framed: true; onClicked: view.run("cutting.remove") }
                            FlatButton { text: qsTr("ここを残す"); enabled: view.chosen; framed: true; onClicked: view.run("cutting.keep") }
                        }
                        Note {
                            Layout.fillWidth: true
                            text: view.editor.cuts.length > 0 ? qsTr("「ここを残す」で、消した所からも残せます")
                                                              : qsTr("「ここを残す」は、最初はそこ以外を全部消します")
                        }

                        Heading { Layout.topMargin: 12; text: qsTr("消した所") }
                        Note { visible: view.editor.cuts.length === 0; text: qsTr("まだありません") }
                        Repeater {
                            model: view.editor.cuts
                            delegate: RowLayout {
                                id: cutRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: 8
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTr("%1 〜 %2").arg(view.clock(cutRow.modelData.from)).arg(view.clock(cutRow.modelData.to))
                                        color: Theme.ink
                                        font.pixelSize: Theme.textSize
                                        font.features: { "tnum": 1 }
                                        wrapMode: Text.Wrap
                                    }
                                    Note {
                                        Layout.fillWidth: true
                                        visible: cutRow.modelData.joined
                                        text: (Math.abs(cutRow.modelData.shift) < 0.005 ? "" : qsTr("%1 秒ずらした　").arg((cutRow.modelData.shift > 0 ? "+" : "") + cutRow.modelData.shift.toFixed(2)))
                                              + qsTr("合い具合 %1%").arg(Math.round(cutRow.modelData.match * 100))
                                    }
                                }
                                FlatButton {
                                    visible: cutRow.modelData.joined
                                    text: qsTr("つなぎ目を聴く")
                                    onClicked: view.hearSeam(cutRow.modelData)
                                }
                                FlatButton {
                                    text: qsTr("元に戻す")
                                    onClicked: view.editor.restore(cutRow.index)
                                }
                            }
                        }
                        CheckRow {
                            Layout.fillWidth: true
                            text: qsTr("波形の合う所でつなぐ（最大 0.25 秒ずらす）")
                            checked: view.options.align
                            onClicked: {
                                view.editor.set("align", checked)
                                checked = Qt.binding(() => view.options.align)
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        Heading { text: qsTr("フェードと音量") }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: view.width < 420 ? 1 : 2
                            columnSpacing: 16
                            rowSpacing: 4

                            Note { text: qsTr("始めを徐々に大きく") }
                            RowLayout {
                                Amount { from: 0; to: 10; stepSize: 0.1; current: view.options.fadeIn; Accessible.name: qsTr("始めを徐々に大きく"); onMoved: view.editor.set("fadeIn", value) }
                                Note { text: view.options.fadeIn > 0 ? qsTr("%1 秒").arg(view.options.fadeIn.toFixed(1)) : qsTr("なし") }
                            }
                            Note { text: qsTr("終わりを徐々に小さく") }
                            RowLayout {
                                Amount { from: 0; to: 10; stepSize: 0.1; current: view.options.fadeOut; Accessible.name: qsTr("終わりを徐々に小さく"); onMoved: view.editor.set("fadeOut", value) }
                                Note { text: view.options.fadeOut > 0 ? qsTr("%1 秒").arg(view.options.fadeOut.toFixed(1)) : qsTr("なし") }
                            }
                            Note { text: qsTr("音量") }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Choice {
                                    implicitWidth: 220
                                    Accessible.name: qsTr("音量")
                                    options: [{ value: "keep", label: qsTr("元のまま") }, { value: "target", label: qsTr("決めた大きさに揃える") },
                                              { value: "shift", label: qsTr("決めた量だけ動かす") }]
                                    current: view.options.level
                                    onPicked: value => view.editor.set("level", value)
                                }
                                Amount {
                                    visible: view.options.level === "target"
                                    from: -30; to: -6; stepSize: 0.5
                                    current: view.options.levelAt
                                    implicitWidth: 140
                                    Accessible.name: qsTr("揃える大きさ")
                                    onMoved: view.editor.set("levelAt", value)
                                }
                                Amount {
                                    visible: view.options.level === "shift"
                                    from: -20; to: 20; stepSize: 0.5
                                    current: view.options.levelBy
                                    implicitWidth: 140
                                    Accessible.name: qsTr("動かす量")
                                    onMoved: view.editor.set("levelBy", value)
                                }
                                Note {
                                    visible: view.options.level !== "keep"
                                    height: Theme.target
                                    verticalAlignment: Text.AlignVCenter
                                    text: view.options.level === "shift" ? qsTr("%1 dB").arg((view.options.levelBy > 0 ? "+" : "") + view.options.levelBy.toFixed(1))
                                        : qsTr("%1 dB").arg(view.options.levelAt.toFixed(1))
                                }
                                Note {
                                    visible: view.options.level === "target" && view.editor.loudness !== undefined
                                    text: qsTr("今は %1 dB").arg(Number(view.editor.loudness).toFixed(1))
                                }
                            }
                        }

                        Heading { Layout.topMargin: 12; text: qsTr("書き出す形") }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: view.width < 420 ? 1 : 2
                            columnSpacing: 16
                            rowSpacing: 4

                            Note { text: qsTr("形式") }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Choice {
                                    implicitWidth: 180
                                    Accessible.name: qsTr("形式")
                                    options: [{ value: "", label: view.editor.ready ? qsTr("元と同じ（%1）").arg(view.formats.find(f => f.id === view.editor.formatFor({}))?.label ?? "") : qsTr("元と同じ") }].concat(view.formats.map(f => ({ value: f.id, label: f.label })))
                                    current: view.saving.format
                                    onPicked: value => view.saving = { format: value, bitrate: 0 }
                                }
                                Choice {
                                    visible: view.format !== null && !view.format.lossless
                                    implicitWidth: 220
                                    Accessible.name: qsTr("音質")
                                    options: [{ value: 0, label: qsTr("元に合わせる（%1 kbps）").arg(view.editor.ready ? view.editor.bitrateFor({ format: view.saving.format, bitrate: 0 }) : 0) }]
                                         .concat((view.format?.bitrates ?? []).map(r => ({ value: r, label: r + " kbps" })))
                                    current: view.saving.bitrate
                                    onPicked: value => view.saving = { format: view.saving.format, bitrate: value }
                                }
                            }
                        }
                        Note {
                            readonly property real rate: view.editor.ready ? view.editor.bitrateFor(view.saving) : 0
                            Layout.fillWidth: true
                            visible: rate > 0
                            text: qsTr("元 %1 MB → およそ %2 MB").arg((view.editor.originalSize() / 1e6).toFixed(1))
                                  .arg((rate * view.editor.resultLength / 8000).toFixed(1))
                        }
                        Note { Layout.fillWidth: true; text: qsTr("別名で書き出し、元のファイルは変えません") }
                    }
                }
            }
            Export { Layout.fillWidth: true; visible: !view.wide }
        }
    }
}
