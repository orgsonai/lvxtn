pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 音の調整。音楽と動画の両方にかかる
Rectangle {
    id: panel

    required property var equalizer // Equalizer
    required property var preferences
    property var level: ({ state: "none" }) // 今鳴っているものの大きさ。Leveler::seen
    property var outputs: []       // つながっている音の出口: [{value, label}]
    property string output: "auto" // 今使っているもの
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

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 16
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: body
            width: parent.width
            spacing: 2

            RowLayout {
                Grip { placer: panel.placer }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("音")
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                }
                FlatButton {
                    text: qsTr("閉じる")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.closed()
                }
            }
            CheckRow {
                Layout.fillWidth: true
                text: qsTr("ファイルごとの音量の差をなくす")
                checked: panel.preferences.values["sound.level"]
                onClicked: {
                    panel.preferences.set("sound.level", checked)
                    checked = Qt.binding(() => panel.preferences.values["sound.level"])
                }
            }
            AdjustRow {
                Layout.fillWidth: true
                opacity: panel.preferences.values["sound.level"] ? 1 : 0.5
                label: qsTr("揃える大きさ")
                hint: qsTr("右へ動かすほど、どのファイルも大きく鳴ります。")
                middle: -16
                most: 12
                unit: " dB"
                current: panel.preferences.values["sound.levelAt"]
                onMoved: value => {
                    panel.preferences.set("sound.levelAt", Math.round(value))
                    panel.preferences.set("sound.level", true)
                }
            }
            Text {
                Layout.fillWidth: true
                visible: panel.preferences.values["sound.level"]
                text: panel.level.state === "measuring" ? qsTr("今のファイルの大きさを測っています。")
                      : panel.level.state !== "known" ? qsTr("動画や曲を鳴らすと、動かした量が出ます。測れないものは、そのままの大きさです。")
                      : Math.abs(panel.level.gain) < 0.05 ? qsTr("今のファイルは %1 dB なので、そのままです。").arg(panel.level.lufs.toFixed(1))
                      : panel.level.gain > 0 ? qsTr("今のファイルは %1 dB なので、%2 dB 上げています。").arg(panel.level.lufs.toFixed(1)).arg(panel.level.gain.toFixed(1))
                      : qsTr("今のファイルは %1 dB なので、%2 dB 下げています。").arg(panel.level.lufs.toFixed(1)).arg((-panel.level.gain).toFixed(1))
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 10
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                spacing: 8
                CheckRow {
                    text: qsTr("イコライザー")
                    checked: panel.equalizer.on
                    onClicked: {
                        panel.equalizer.on = checked
                        checked = Qt.binding(() => panel.equalizer.on)
                    }
                }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("イコライザーの形")
                    options: panel.equalizer.presets
                    current: panel.equalizer.preset
                    displayText: panel.equalizer.preset ? panel.equalizer.presets.find(p => p.value === panel.equalizer.preset).label
                                                        : qsTr("自分で決めた形")
                    onPicked: value => {
                        panel.equalizer.use(value)
                        panel.equalizer.on = true
                    }
                }
            }
            Repeater {
                model: panel.equalizer.labels
                delegate: AdjustRow {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    opacity: panel.equalizer.on ? 1 : 0.5
                    label: modelData
                    most: 12
                    step: 0.5
                    current: panel.equalizer.gains[index]
                    onMoved: value => {
                        panel.equalizer.setGain(index, value)
                        panel.equalizer.on = true // 動かしたのに変わらない、とならないように
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: panel.equalizer.headroom < 0
                      ? qsTr("音が割れないように、全体を %1 dB 下げています。").arg((-panel.equalizer.headroom).toFixed(1))
                      : qsTr("数字を押すと 0 に戻ります。")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 10
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                spacing: 8
                Text {
                    text: qsTr("音の出口")
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                }
                Choice {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("音の出口")
                    options: [{ value: "auto", label: qsTr("おまかせ") }].concat(panel.outputs)
                    current: panel.output
                    onPicked: value => panel.preferences.set("sound.device", value)
                }
            }
            CheckRow {
                Layout.fillWidth: true
                text: qsTr("ほかのアプリの音と混ぜずに出す")
                checked: panel.preferences.values["sound.exclusive"]
                onClicked: {
                    panel.preferences.set("sound.exclusive", checked)
                    checked = Qt.binding(() => panel.preferences.values["sound.exclusive"])
                }
            }
            Text {
                Layout.fillWidth: true
                visible: panel.output !== panel.preferences.values["sound.device"]
                text: qsTr("前に選んだ出口が見つからないので、おまかせで鳴らしています。")
                color: Theme.sub
                font.pixelSize: Theme.smallSize
                wrapMode: Text.Wrap
            }
        }
    }
}
