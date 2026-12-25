pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 今の動画の字幕と音声。大きさと位置は、次の動画でも同じものを使う
Rectangle {
    id: panel

    required property MpvPlayer player
    required property var view        // VideoView
    required property var preferences
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal closed

    implicitHeight: body.implicitHeight + 24
    color: Theme.surface

    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle { width: parent.width; height: 1; color: Theme.line }
    Rectangle { width: 1; height: parent.height; color: Theme.line }

    FileDialog {
        id: addFile
        title: qsTr("字幕のファイルを選ぶ")
        nameFilters: [qsTr("字幕 (*.srt *.ass *.ssa *.vtt *.sub *.idx *.sup *.smi *.lrc)"), qsTr("すべて (*)")]
        onAccepted: panel.player?.addSubtitle(selectedFile)
    }

    component Label: Text {
        color: Theme.sub
        font.pixelSize: Theme.smallSize
    }
    // 0.1 秒ずつ動かす。真ん中を押すと 0 に戻る
    component Delay: Row {
        id: delay
        property real value: 0
        signal moved(real value)
        function by(step) { moved(Math.round((value + step) * 10) / 10) }
        FlatButton { text: "−"; Accessible.name: qsTr("0.1 秒早く"); onClicked: delay.by(-0.1) }
        FlatButton {
            width: 92
            text: qsTr("%1 秒").arg((delay.value > 0.04 ? "+" : "") + delay.value.toFixed(1))
            Accessible.name: qsTr("ずれを 0 に戻す")
            onClicked: delay.moved(0)
        }
        FlatButton { text: "+"; Accessible.name: qsTr("0.1 秒遅く"); onClicked: delay.by(0.1) }
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 16
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        GridLayout {
            id: body
            width: parent.width
            columns: 2
            columnSpacing: 12
            rowSpacing: 6

            Label { text: qsTr("字幕"); Grip { placer: panel.placer } }
            RowLayout {
                Grip { placer: panel.placer }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("字幕")
                    options: panel.player?.subtitles ?? []
                    current: panel.player?.subtitle ?? 0
                    onPicked: value => panel.player.selectTrack("subtitle", value)
                }
                FlatButton {
                    text: qsTr("閉じる")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.closed()
                }
            }
            Label { text: "" }
            FlatButton { text: qsTr("ファイルから足す"); onClicked: addFile.open() }

            Label { visible: second.visible; text: qsTr("2 つ目") }
            Choice {
                id: second
                visible: (panel.player?.subtitles.length ?? 0) > 2
                Layout.fillWidth: true
                Accessible.name: qsTr("上に出す、2 つ目の字幕")
                options: panel.player?.subtitles ?? []
                current: panel.player?.secondSubtitle ?? 0
                onPicked: value => panel.player.selectTrack("second", value)
            }

            Label { text: qsTr("字幕のずれ") }
            Delay {
                value: panel.player?.subtitleDelay ?? 0
                onMoved: value => panel.player.setSubtitleDelay(value)
            }

            Label { text: qsTr("大きさ・位置") }
            RowLayout {
                Repeater {
                    model: ["subtitle.scale", "subtitle.position"]
                    delegate: Choice {
                        required property string modelData
                        readonly property var item: panel.preferences.items.find(i => i.key === modelData)
                        Layout.fillWidth: true
                        Accessible.name: item.label
                        options: item.options
                        current: panel.preferences.values[modelData]
                        onPicked: value => panel.preferences.set(modelData, value)
                    }
                }
            }

            Label { text: qsTr("書体") }
            Choice {
                id: fonts
                readonly property string now: panel.preferences.values["subtitle.font"]
                Layout.fillWidth: true
                Accessible.name: qsTr("字幕の書体")
                // 書体は数百あることもあるので、欄を開いている間だけ並べる
                options: [{ value: "", label: qsTr("おまかせ") }].concat(
                    panel.visible ? Qt.fontFamilies().filter(f => f && !f.startsWith(".")).map(f => ({ value: f, label: f }))
                                  : [])
                current: now
                displayText: now || qsTr("おまかせ")
                onPicked: value => panel.preferences.set("subtitle.font", value)
            }

            Label { text: qsTr("文字コード") }
            Choice {
                Layout.fillWidth: true
                Accessible.name: qsTr("字幕の文字コード")
                options: [
                    { value: "", label: qsTr("自動") },
                    { value: "UTF-8", label: "UTF-8" },
                    { value: "CP932", label: "Shift_JIS" },
                    { value: "EUC-JP", label: "EUC-JP" },
                    { value: "GB18030", label: qsTr("中国語（簡体字）") },
                    { value: "BIG5", label: qsTr("中国語（繁体字）") },
                    { value: "CP949", label: qsTr("韓国語") },
                    { value: "CP1252", label: qsTr("西ヨーロッパ") }
                ]
                current: panel.view?.subtitleEncoding ?? ""
                onPicked: value => panel.view.subtitleEncoding = value
            }

            Rectangle { Layout.columnSpan: 2; Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

            Label { text: qsTr("音声") }
            Choice {
                Layout.fillWidth: true
                enabled: count > 0
                Accessible.name: qsTr("音声")
                options: panel.player?.audioTracks ?? []
                current: panel.player?.audioTrack ?? 0
                displayText: count > 0 ? currentText : qsTr("無し")
                onPicked: value => panel.player.selectTrack("audio", value)
            }
            Label { text: qsTr("音声のずれ") }
            Delay {
                value: panel.player?.audioDelay ?? 0
                onMoved: value => panel.player.setAudioDelay(value)
            }
        }
    }
}
