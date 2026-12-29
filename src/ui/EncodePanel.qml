pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// まとめて変換の設定と進み具合。始める前に、何が起きるかを数で出す
Rectangle {
    id: panel

    required property var playlist
    signal closed

    readonly property var encoder: playlist.encoder
    readonly property var formats: encoder.formats()
    property var settings: encoder.settings()
    readonly property var format: formats.find(f => f.id === settings.format) ?? formats[0]
    property var preview: ({ jobs: 0, existing: 0, skipped: 0, lossyAgain: 0, movies: 0, lostSubtitles: 0, example: "" })
    // 一覧で揃えていなければ、それと同じにするものが無い
    readonly property string level: settings.level === "list" && !playlist.align ? "keep" : settings.level
    readonly property bool narrow: width < 560

    implicitHeight: foot.implicitHeight + 22 + (encoder.running ? 0 : body.implicitHeight + 16)
    color: Theme.surface

    function change(key, value) {
        const next = Object.assign({}, settings)
        next[key] = value
        if (key === "format") {
            next.bitrate = 0
            next.bits = 0
        }
        settings = next
        refresh()
    }
    function refresh() {
        preview = encoder.preview(settings)
        if (level === "target")
            playlist.measure() // 測ってあるものは、測り直さない
    }

    Component.onCompleted: refresh()
    Connections {
        target: panel.playlist
        function onContentChanged() { panel.refresh() }
        function onAnalyzed() { panel.refresh() }
        function onSelectionChanged() { panel.refresh() }
    }
    Connections {
        target: panel.encoder
        function onChanged() { panel.refresh() }
    }

    FolderDialog {
        id: chooseFolder
        title: qsTr("保存先を選ぶ")
        onAccepted: panel.change("directory", String(selectedFolder))
    }

    component Label: Text {
        Layout.topMargin: panel.narrow ? 6 : 0
        color: Theme.sub
        font.pixelSize: Theme.smallSize
    }

    Rectangle { width: parent.width; height: 1; color: Theme.line }

    Flickable {
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.bottomMargin: foot.implicitHeight + 18
        visible: !panel.encoder.running
        contentHeight: body.implicitHeight + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: body
            x: 16
            y: 12
            width: parent.width - 32
            spacing: 10

            GridLayout {
                Layout.fillWidth: true
                columns: panel.narrow ? 1 : 2
                columnSpacing: 16
                rowSpacing: panel.narrow ? 4 : 8

                Label { text: qsTr("設定") }
                Flow {
                    id: presetRow
                    Layout.fillWidth: true
                    spacing: 8
                    property bool naming: false
                    readonly property var names: panel.encoder.presets
                    readonly property string now: names.length > 0 ? panel.encoder.presetOf(panel.settings) : ""
                    function keep() {
                        if (!presetName.text.trim())
                            return
                        panel.encoder.savePreset(presetName.text, panel.settings)
                        naming = false
                    }
                    Choice {
                        visible: presetRow.names.length > 0 && !presetRow.naming
                        implicitWidth: 220
                        Accessible.name: qsTr("名前を付けて残した設定")
                        options: presetRow.names.map(n => ({ value: n, label: n }))
                        current: presetRow.now
                        displayText: presetRow.now || qsTr("残した設定から選ぶ")
                        onPicked: value => {
                            panel.settings = panel.encoder.preset(value)
                            panel.refresh()
                        }
                    }
                    FlatButton {
                        visible: !presetRow.naming && !presetRow.now
                        text: qsTr("今の設定に名前を付けて残す")
                        onClicked: {
                            presetRow.naming = true
                            presetName.text = ""
                            presetName.forceActiveFocus()
                        }
                    }
                    FlatButton {
                        visible: !presetRow.naming && presetRow.now
                        text: qsTr("この設定を消す")
                        onClicked: panel.encoder.removePreset(presetRow.now)
                    }
                    Field {
                        id: presetName
                        visible: presetRow.naming
                        width: 220
                        placeholderText: qsTr("名前（例: 車で聴く用）")
                        onAccepted: presetRow.keep()
                        Keys.onEscapePressed: presetRow.naming = false
                    }
                    FlatButton {
                        visible: presetRow.naming
                        enabled: presetName.text.trim() !== ""
                        text: presetRow.names.includes(presetName.text.trim()) ? qsTr("上書きする") : qsTr("残す")
                        onClicked: presetRow.keep()
                    }
                    FlatButton { visible: presetRow.naming; text: qsTr("やめる"); onClicked: presetRow.naming = false }
                }

                Label { text: qsTr("形式") }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Choice {
                        Accessible.name: qsTr("形式")
                        implicitWidth: 120
                        options: panel.formats.map(f => ({ value: f.id, label: f.label }))
                        current: panel.settings.format
                        onPicked: value => panel.change("format", value)
                    }
                    Choice {
                        visible: !panel.format.lossless
                        Accessible.name: qsTr("音質")
                        options: [{ value: 0, label: qsTr("元に合わせる") }].concat(panel.format.bitrates.map(b => ({ value: b, label: b + " kbps" })))
                        current: panel.settings.bitrate
                        onPicked: value => panel.change("bitrate", value)
                    }
                    Choice {
                        visible: panel.format.lossless
                        implicitWidth: 176
                        Accessible.name: qsTr("ビット深度")
                        options: panel.format.id === "wav"
                                 ? [{ value: 0, label: "16 bit" }, { value: 24, label: "24 bit" }]
                                 : [{ value: 0, label: qsTr("ビット深度は自動") }, { value: 16, label: "16 bit" }]
                        current: panel.settings.bits
                        onPicked: value => panel.change("bits", value)
                    }
                    Choice {
                        visible: panel.format.id !== "opus"
                        implicitWidth: 208
                        Accessible.name: qsTr("サンプリング周波数")
                        options: [{ value: 0, label: qsTr("周波数は元のまま") }]
                            .concat([44100, 48000, 88200, 96000].map(r => ({ value: r, label: r + " Hz" })))
                        current: panel.settings.sampleRate
                        onPicked: value => panel.change("sampleRate", value)
                    }
                }

                Label { visible: panel.preview.movies > 0; text: qsTr("動画（%1 本）").arg(panel.preview.movies) }
                Flow {
                    id: movies
                    Layout.fillWidth: true
                    visible: panel.preview.movies > 0
                    spacing: 8
                    readonly property bool on: panel.settings.movies === "convert"
                    readonly property var boxes: panel.encoder.containers()
                    readonly property var box: boxes.find(b => b.id === panel.settings.movieContainer) ?? boxes[0]
                    readonly property string codec: box.codecs.includes(panel.settings.movieCodec)
                                                    ? panel.settings.movieCodec : box.codecs[0]
                    readonly property bool gpuReady: panel.encoder.gpuCodecs.includes(codec)
                    onOnChanged: {
                        if (on)
                            panel.encoder.checkGpu()
                    }
                    Component.onCompleted: {
                        if (on)
                            panel.encoder.checkGpu()
                    }
                    Choice {
                        implicitWidth: 176
                        Accessible.name: qsTr("動画をどうするか")
                        options: [
                            { value: "audio", label: qsTr("音だけ取り出す") },
                            { value: "convert", label: qsTr("動画のまま変換") },
                            { value: "skip", label: qsTr("変換しない") }
                        ]
                        current: panel.settings.movies
                        onPicked: value => panel.change("movies", value)
                    }
                    Choice {
                        visible: movies.on
                        implicitWidth: 120
                        Accessible.name: qsTr("動画の入れ物")
                        options: movies.boxes.map(b => ({ value: b.id, label: b.label }))
                        current: movies.box.id
                        onPicked: value => panel.change("movieContainer", value)
                    }
                    Choice {
                        visible: movies.on
                        implicitWidth: 176
                        Accessible.name: qsTr("映像の形式")
                        readonly property var labels: ({ h264: qsTr("H.264（どこでも）"), hevc: "HEVC", av1: qsTr("AV1（小さい）"), vp9: "VP9" })
                        options: movies.box.codecs.map(c => ({ value: c, label: labels[c] }))
                        current: movies.codec
                        onPicked: value => panel.change("movieCodec", value)
                    }
                    Choice {
                        visible: movies.on
                        implicitWidth: 120
                        Accessible.name: qsTr("画質")
                        options: [{ value: 0, label: qsTr("きれい") }, { value: 1, label: qsTr("ふつう") }, { value: 2, label: qsTr("小さく") }]
                        current: panel.settings.movieQuality
                        onPicked: value => panel.change("movieQuality", value)
                    }
                    Choice {
                        visible: movies.on
                        implicitWidth: 208
                        Accessible.name: qsTr("絵の大きさ")
                        options: [{ value: 0, label: qsTr("大きさは元のまま") }]
                            .concat([1080, 720, 480].map(h => ({ value: h, label: (panel.settings.movieRedraw && panel.encoder.canRedraw ? qsTr("%1p まで") : qsTr("%1p まで縮める")).arg(h) })))
                        current: panel.settings.movieHeight
                        onPicked: value => panel.change("movieHeight", value)
                    }
                    Choice {
                        visible: movies.on && panel.encoder.canRedraw
                        implicitWidth: 208
                        Accessible.name: qsTr("AI で細かく描き直す")
                        options: [
                            { value: "", label: qsTr("AI で描き直さない") },
                            { value: "film", label: qsTr("AI で描き直す: 実写") },
                            { value: "anime", label: qsTr("AI で描き直す: アニメ") }
                        ]
                        current: panel.settings.movieRedraw
                        onPicked: value => panel.change("movieRedraw", value)
                    }
                    CheckRow {
                        visible: movies.on && movies.gpuReady
                        text: qsTr("GPU で速く作る（少し大きくなる）")
                        checked: panel.settings.movieGpu
                        onToggled: panel.change("movieGpu", checked)
                    }
                }

                Label { text: qsTr("音量") }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Choice {
                        implicitWidth: 260
                        Accessible.name: qsTr("音量")
                        options: [{ value: "keep", label: qsTr("元のまま") }]
                            .concat(panel.playlist.align ? [{ value: "list", label: qsTr("一覧の「音量を揃える」と同じ") }] : [])
                            .concat([{ value: "target", label: qsTr("決めた大きさに揃える") }, { value: "shift", label: qsTr("決めた量だけ動かす") }])
                        current: panel.level
                        onPicked: value => panel.change("level", value)
                    }
                    Slider {
                        id: loud
                        readonly property bool aim: panel.level === "target"
                        readonly property string key: aim ? "levelAt" : "levelBy"
                        visible: aim || panel.level === "shift"
                        implicitWidth: 180
                        implicitHeight: Theme.target
                        from: aim ? -30 : -20
                        to: aim ? -6 : 20
                        stepSize: 0.5
                        focusPolicy: Qt.TabFocus
                        Accessible.name: aim ? qsTr("揃える大きさ") : qsTr("動かす量")
                        onMoved: panel.change(key, value)
                        Binding on value {
                            when: !loud.pressed
                            value: panel.settings[loud.key]
                            restoreMode: Binding.RestoreNone
                        }
                        background: Rectangle { y: (loud.height - height) / 2; width: loud.width; height: 3; color: Theme.line }
                        handle: Rectangle {
                            x: loud.visualPosition * (loud.width - width)
                            y: (loud.height - height) / 2
                            width: 12
                            height: 12
                            radius: 6
                            color: Theme.ink
                            border.width: loud.visualFocus ? 2 : 0
                            border.color: Theme.accent
                        }
                    }
                    Text {
                        visible: loud.visible
                        height: Theme.target
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("%1 dB").arg((!loud.aim && panel.settings.levelBy > 0 ? "+" : "") + Number(panel.settings[loud.key]).toFixed(1))
                        color: Theme.ink
                        font.pixelSize: Theme.textSize
                        font.features: { "tnum": 1 }
                    }
                }

                Label { text: qsTr("保存先") }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Field {
                        Layout.fillWidth: true
                        text: decodeURIComponent(String(panel.settings.directory).replace(/^file:\/\//, ""))
                        Accessible.name: qsTr("保存先")
                        onEditingFinished: panel.change("directory", text)
                    }
                    FlatButton { text: qsTr("選ぶ"); onClicked: chooseFolder.open() }
                }

                Label { text: qsTr("名前") }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Field {
                        Layout.fillWidth: true
                        text: panel.settings.nameTemplate
                        Accessible.name: qsTr("名前の付け方")
                        onTextEdited: panel.change("nameTemplate", text)
                    }
                    Text {
                        Layout.fillWidth: true
                        text: (panel.preview.example ? qsTr("例: %1　").arg(panel.preview.example) : "")
                              + qsTr("使えるもの: {番号} {曲名} {歌手} {アルバム} {元の名前}")
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                        wrapMode: Text.Wrap
                    }
                }

                Label { text: qsTr("同じ名前") }
                Choice {
                    implicitWidth: 220
                    Accessible.name: qsTr("保存先に同じ名前がある時")
                    options: [
                        { value: "rename", label: qsTr("(2) を付けて残す") },
                        { value: "skip", label: qsTr("その曲は変換しない") },
                        { value: "overwrite", label: qsTr("上書きする") }
                    ]
                    current: panel.settings.existing
                    onPicked: value => panel.change("existing", value)
                }

                Label { text: qsTr("そのほか") }
                Flow {
                    Layout.fillWidth: true
                    spacing: 16
                    CheckRow {
                        text: qsTr("選んだ %1 曲だけ").arg(panel.playlist.selectedCount)
                        enabled: panel.playlist.selectedCount > 0
                        checked: panel.settings.onlySelected && panel.playlist.selectedCount > 0
                        onClicked: {
                            panel.change("onlySelected", checked)
                            checked = Qt.binding(() => panel.settings.onlySelected && panel.playlist.selectedCount > 0)
                        }
                    }
                    CheckRow {
                        text: qsTr("変わらない曲はそのまま写す")
                        checked: panel.settings.copyUnchanged
                        onToggled: panel.change("copyUnchanged", checked)
                    }
                    CheckRow {
                        text: qsTr("変換後の曲でプレイリストを作る")
                        checked: panel.settings.makePlaylist
                        onToggled: panel.change("makePlaylist", checked)
                    }
                }
            }
        }
    }

    // 見通しと、始める・止める。設定が長くても、いつも見える
    ColumnLayout {
        id: foot
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        anchors.bottomMargin: 10
        spacing: 8

        // 始める前の見通し
        Text {
            Layout.fillWidth: true
            visible: !panel.encoder.running
            text: {
                const parts = [qsTr("%1 曲を変換します。元のファイルは変えません。").arg(panel.preview.jobs)]
                if (panel.preview.existing > 0)
                    parts.push(qsTr("%1 曲は、保存先に同じ名前があります。").arg(panel.preview.existing))
                if (panel.preview.skipped > 0)
                    parts.push(qsTr("%1 曲は変換しません。").arg(panel.preview.skipped))
                if (movies.on && panel.preview.movies > 0 && panel.encoder.canRedraw && panel.settings.movieRedraw)
                    parts.push(panel.settings.movieHeight > 0
                               ? qsTr("動画は AI で縦横 2 倍（%1p まで）に描き直します。時間がかかります。").arg(panel.settings.movieHeight)
                               : qsTr("動画は AI で縦横 2 倍（4K まで）に描き直します。時間がかかります。"))
                if (panel.preview.lossyAgain > 0)
                    parts.push(qsTr("%1 曲は圧縮し直すので、音が少し落ちます。").arg(panel.preview.lossyAgain))
                if (panel.preview.lostSubtitles > 0)
                    parts.push(qsTr("字幕 %1 本は、この入れ物に入れられないので抜けます。").arg(panel.preview.lostSubtitles))
                return parts.join(" ")
            }
            color: Theme.ink
            font.pixelSize: Theme.smallSize
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            visible: text
            text: panel.encoder.running
                  ? qsTr("%1 / %2 曲　%3%").arg(panel.encoder.finished + panel.encoder.failed)
                        .arg(panel.encoder.total).arg(Math.floor(panel.encoder.progress * 100))
                  : panel.encoder.message
            textFormat: Text.PlainText
            color: panel.encoder.failed > 0 ? Theme.danger : Theme.ink
            font.pixelSize: Theme.textSize
            font.features: { "tnum": 1 }
            wrapMode: Text.Wrap
        }
        Rectangle {
            Layout.fillWidth: true
            visible: panel.encoder.running
            implicitHeight: 3
            color: Theme.line
            Rectangle {
                width: parent.width * panel.encoder.progress
                height: parent.height
                color: Theme.ink
            }
        }
        Row {
            spacing: 8
            FlatButton {
                readonly property bool measuring: (panel.level === "target" || panel.level === "list") && panel.playlist.unmeasured > 0
                visible: !panel.encoder.running
                enabled: panel.preview.jobs > 0 && !measuring
                text: measuring ? qsTr("音量を測っています") : qsTr("変換を始める")
                framed: true
                onClicked: panel.encoder.start(Object.assign({}, panel.settings, {
                    level: panel.level,
                    movieRedraw: movies.on && panel.encoder.canRedraw ? panel.settings.movieRedraw : "",
                    movieGpu: panel.settings.movieGpu && movies.gpuReady
                }))
            }
            FlatButton {
                visible: panel.encoder.running
                text: qsTr("止める")
                framed: true
                onClicked: panel.encoder.stop()
            }
            FlatButton {
                visible: !panel.encoder.running && panel.encoder.total > 0 && panel.encoder.remaining > 0
                text: qsTr("残り %1 曲をもう一度").arg(panel.encoder.remaining)
                onClicked: panel.encoder.resume()
            }
            FlatButton {
                text: qsTr("たたむ")
                onClicked: panel.closed()
            }
        }
    }
}
