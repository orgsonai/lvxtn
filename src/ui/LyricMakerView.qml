pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 歌詞に時刻を付ける。書く → 行の頭 → 文字ごと、の順に進む
Rectangle {
    id: view

    required property var maker // LyricMaker
    required property MpvPlayer player
    required property var actions // Actions。キーの名前を出すため
    property string title: ""
    property string song: "" // 今鳴っている曲
    property int now: -1     // 今歌っている行
    signal run(string action)
    signal said(string text)
    signal failed(string reason)
    signal saved
    signal done // 文字の欄を離れて、キー操作を画面へ戻す

    function key(action) {
        void actions.changes() // 割り当てが替わったら読み直す
        const all = actions.inputs(action)
        return all.length > 0 ? actions.describe(all[0]) : ""
    }
    function markHere() { tracer.markHere() }
    function commit() {
        if (maker.stage === 0)
            maker.setText(words.text)
    }
    function choose(stage) {
        commit()
        maker.stage = stage
        if (stage === 0) {
            words.text = maker.text()
            words.forceActiveFocus()
        } else {
            done()
        }
    }
    function save() {
        commit()
        const reason = maker.save(letters.checked)
        if (reason) {
            failed(reason)
        } else {
            said(qsTr("保存しました: %1").arg(maker.target()))
            saved()
        }
    }
    // 途中のものは覚えてあるので、確かめずに閉じてよい
    function leave() {
        commit()
        player.speed = 1
        maker.close()
        done()
    }

    color: Theme.ground
    onSongChanged: {
        // 次の曲へ進んだ。前の曲の時刻に混ざらないように終える
        if (maker.path !== "" && maker.path !== song) {
            leave()
            said(qsTr("曲が替わったので、歌詞作りを終えました。続きは覚えてあります"))
        }
    }
    Connections {
        target: view.maker
        function onOpened() {
            if (view.maker.path !== "")
                view.choose(view.maker.stage)
        }
        function onChanged() {
            if (view.maker.stage > 0)
                list.follow()
        }
    }
    Connections {
        target: view.player
        enabled: view.visible
        function onPositionChanged() { view.now = view.maker.rowAt(view.player.position) }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onClicked: view.done()
        onWheel: wheel => wheel.accepted = true
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: view.title
                textFormat: Text.PlainText
                color: Theme.ink
                font.pixelSize: Theme.titleSize
                elide: Text.ElideRight
            }
            FlatButton {
                text: qsTr("歌詞作りを終える")
                glyph: "M7 7l10 10M17 7L7 17"
                onClicked: view.run("making.close")
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: [qsTr("歌詞を書く"), qsTr("行の頭"), qsTr("文字ごと"), qsTr("なぞる")]
                delegate: FlatButton {
                    required property int index
                    required property string modelData
                    text: modelData
                    on: view.maker.stage === index
                    enabled: index === 0 || view.maker.count > 0 || words.text.trim() !== ""
                    onClicked: {
                        view.choose(index)
                        if (index > 0)
                            view.player.seekTo(view.maker.resumeAt()) // 続きの所から聴く
                    }
                }
            }
            Choice {
                visible: view.maker.stage > 0
                implicitWidth: 144
                Accessible.name: qsTr("曲の速さ")
                options: [0.5, 0.6, 0.75, 1].map(s => ({ value: s, label: qsTr("速さ %1 倍").arg(s) }))
                current: view.player.speed
                onPicked: value => {
                    view.player.speed = value
                    view.done()
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: view.maker.stage === 0
            text: qsTr("1 行ずつ書くか、貼り付けます。書いたら「行の頭」へ進みます。")
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: view.maker.stage === 0
            TextArea {
                id: words
                color: Theme.ink
                placeholderText: qsTr("ここに歌詞")
                placeholderTextColor: Theme.sub
                selectionColor: Theme.sub
                selectedTextColor: Theme.ground
                font.pixelSize: Theme.textSize
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                Accessible.name: qsTr("歌詞")
                Keys.onEscapePressed: view.run("making.close")
                background: Rectangle {
                    color: "transparent"
                    border.color: words.activeFocus ? Theme.sub : Theme.line
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: view.maker.stage > 0
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.maker.count
            ScrollBar.vertical: ScrollBar {}
            function follow() {
                if (!moving && view.maker.row >= 0 && view.maker.row < count)
                    positionViewAtIndex(view.maker.row, ListView.Center)
            }
            delegate: Rectangle {
                id: line
                required property int index
                readonly property bool here: index === view.maker.row
                width: list.width
                height: Math.max(Theme.target, text.implicitHeight + 12)
                color: here ? Theme.raised : "transparent"
                Text {
                    id: time
                    x: 12
                    width: 72
                    anchors.verticalCenter: parent.verticalCenter
                    text: (view.maker.revision, view.maker.timeOf(line.index))
                    color: line.index === view.now ? Theme.accent : Theme.sub
                    font.pixelSize: Theme.smallSize
                    font.features: { "tnum": 1 }
                }
                Text {
                    id: text
                    x: 96
                    width: parent.width - 108
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.StyledText
                    text: (view.maker.revision, view.maker.stage, view.maker.shown(line.index, Theme.ink, Theme.sub))
                    font.pixelSize: line.here ? Math.round(Theme.textSize * 1.5) : Theme.textSize
                    wrapMode: Text.Wrap
                }
                TapHandler {
                    onTapped: {
                        view.maker.go(line.index)
                        view.player.seekTo(view.maker.resumeAt())
                        view.done()
                    }
                }
            }
        }

        LyricTracer {
            id: tracer
            Layout.fillWidth: true
            visible: view.maker.stage === 3
            maker: view.maker
            player: view.player
            onSaid: text => view.said(text)
            onToggled: view.run("making.toggle")
            onDone: view.done()
        }
        Text {
            Layout.fillWidth: true
            visible: view.maker.stage > 0
            text: (view.maker.left > 0 ? qsTr("あと %1 行。").arg(view.maker.left) : qsTr("全部の行に付きました。"))
                + (view.maker.stage === 3
                   ? qsTr("歌い出しを決め、上の歌詞を引いてなぞり、秒を入れて Enter。流しながら %1 を押すと、今までの長さが入ります。").arg(view.key("making.mark"))
                   : view.maker.stage === 1
                   ? qsTr("行の歌い出しで %1 を押します。").arg(view.key("making.mark"))
                   : qsTr("下線の文字を歌う時に %1、間が空く前の歌い終わりで %2 を押します。").arg(view.key("making.mark")).arg(view.key("making.finish")))
                + qsTr("間違えたら %1。ずれは %2 と %3 で直せます。").arg(view.key("making.undo")).arg(view.key("making.earlier")).arg(view.key("making.later"))
            color: Theme.sub
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            FlatButton {
                visible: view.maker.stage > 0
                framed: true
                text: view.maker.stage !== 3 ? qsTr("時刻を付ける") : tracer.chosen ? qsTr("ここまで歌う") : qsTr("ここから歌う")
                focusPolicy: Qt.NoFocus // 押した後も、キーで続けられるように
                onPressed: view.run("making.mark") // 離した時ではなく、押した瞬間
            }
            FlatButton {
                visible: view.maker.stage === 2
                text: qsTr("歌い終わり")
                focusPolicy: Qt.NoFocus
                onPressed: view.run("making.finish")
            }
            FlatButton {
                visible: view.maker.stage > 0
                enabled: view.maker.canUndo
                text: qsTr("1 つ戻す")
                focusPolicy: Qt.NoFocus
                onClicked: view.run("making.undo")
            }
            FlatButton {
                visible: view.maker.stage > 0
                text: view.player.paused || view.player.ended ? qsTr("再生") : qsTr("一時停止")
                focusPolicy: Qt.NoFocus
                onClicked: view.run("making.toggle")
            }
            FlatButton { text: qsTr("保存"); focusPolicy: Qt.NoFocus; onClicked: view.save() }
            CheckRow {
                id: letters
                text: qsTr("文字ごとの時刻も書く")
                checked: true
                focusPolicy: Qt.NoFocus
            }
        }
    }
}
