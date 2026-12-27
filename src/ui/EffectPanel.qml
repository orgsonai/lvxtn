pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 音楽のタブに流すエフェクトを選ぶ。名前を押すとすぐ出て、四角で入 / 切する
Rectangle {
    id: panel

    required property var deck // EffectDeck
    required property var preferences
    property Placer placer: null
    signal closed

    readonly property var choices: preferences.items.find(i => i.key === "effect.seconds").options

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
                CheckRow {
                    Layout.fillWidth: true
                    text: qsTr("エフェクト")
                    checked: panel.deck.on
                    onClicked: {
                        panel.deck.on = checked
                        checked = Qt.binding(() => panel.deck.on)
                    }
                }
                FlatButton {
                    text: qsTr("閉じる")
                    glyph: "M7 7l10 10M17 7L7 17"
                    onClicked: panel.closed()
                }
            }
            RowLayout {
                spacing: 8
                CheckRow {
                    Layout.fillWidth: true
                    text: qsTr("ランダムに替える")
                    checked: panel.deck.random
                    onClicked: {
                        panel.deck.random = checked
                        checked = Qt.binding(() => panel.deck.random)
                    }
                }
                Choice {
                    Layout.preferredWidth: 110
                    enabled: panel.deck.random
                    opacity: enabled ? 1 : 0.4
                    Accessible.name: qsTr("エフェクトが替わるまで")
                    options: panel.choices
                    current: panel.preferences.values["effect.seconds"]
                    onPicked: value => panel.preferences.set("effect.seconds", value)
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 6
                Layout.bottomMargin: 6
                implicitHeight: 1
                color: Theme.line
            }
            Repeater {
                model: panel.deck.effects.length // 数は変わらない。値だけを読み直して、行を作り直さない
                delegate: RowLayout {
                    id: row
                    required property int index
                    readonly property var effect: panel.deck.effects[index]
                    readonly property bool here: effect.id === panel.deck.now
                    Layout.fillWidth: true
                    spacing: 0
                    CheckRow {
                        Layout.preferredWidth: 28
                        text: ""
                        Accessible.name: row.effect.label
                        checked: row.effect.used
                        onClicked: {
                            panel.deck.use(row.effect.id, checked)
                            checked = Qt.binding(() => row.effect.used)
                        }
                    }
                    AbstractButton {
                        id: pick
                        Layout.fillWidth: true
                        implicitHeight: Theme.target
                        focusPolicy: Qt.TabFocus
                        Accessible.name: qsTr("%1を出す").arg(row.effect.label)
                        onClicked: panel.deck.show(row.effect.id)
                        background: Rectangle {
                            color: row.here || pick.hovered ? Theme.raised : "transparent"
                            border.width: pick.visualFocus ? 2 : 0
                            border.color: Theme.accent
                        }
                        contentItem: Text {
                            leftPadding: 10
                            verticalAlignment: Text.AlignVCenter
                            text: row.effect.label
                            color: row.here ? Theme.accent : row.effect.used ? Theme.ink : Theme.sub
                            font.pixelSize: Theme.textSize
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            FlatButton {
                enabled: panel.deck.effects.some(e => !e.used)
                opacity: enabled ? 1 : 0.4
                text: qsTr("全部入れる")
                onClicked: panel.deck.useAll()
            }
        }
    }
}
