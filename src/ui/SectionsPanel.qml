pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 今の動画の区切り。押すとその頭へ飛ぶ
Rectangle {
    id: panel

    required property MpvPlayer player
    signal picked(int index)
    signal closed

    implicitHeight: head.height + list.contentHeight + 25
    color: Theme.surface

    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle { width: parent.width; height: 1; color: Theme.line }
    Rectangle { width: 1; height: parent.height; color: Theme.line }

    Item {
        id: head
        x: 16
        y: 12
        width: parent.width - 28
        height: Theme.target
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("区切り")
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
        FlatButton {
            anchors.right: parent.right
            text: qsTr("閉じる")
            glyph: "M7 7l10 10M17 7L7 17"
            onClicked: panel.closed()
        }
    }

    Text {
        x: 16
        anchors.top: head.bottom
        width: parent.width - 32
        height: Theme.row
        visible: list.count === 0
        text: qsTr("この動画には区切りが入っていません。")
        color: Theme.sub
        font.pixelSize: Theme.textSize
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        x: 1
        width: parent.width - 1
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: panel.player?.sections ?? []
        ScrollBar.vertical: ScrollBar {}

        // 自分で一覧を動かしている間は、引き戻さない
        readonly property int now: panel.player?.section ?? -1
        function follow() {
            if (now >= 0 && now < count && !over.hovered)
                positionViewAtIndex(now, ListView.Contain)
        }
        onNowChanged: follow()
        onVisibleChanged: follow()
        HoverHandler { id: over }

        delegate: AbstractButton {
            id: row
            required property int index
            required property var modelData
            readonly property bool here: index === list.now

            width: list.width
            height: Theme.row
            focusPolicy: Qt.TabFocus
            hoverEnabled: true
            text: modelData.title
            Accessible.name: Theme.clock(modelData.start) + " " + text
            onClicked: panel.picked(index)
            onActiveFocusChanged: {
                if (activeFocus)
                    list.positionViewAtIndex(index, ListView.Contain)
            }

            background: Rectangle {
                color: row.down ? Theme.line : row.hovered ? Theme.raised : "transparent"
                border.width: row.visualFocus ? 2 : 0
                border.color: Theme.accent
                Rectangle {
                    width: 2
                    height: parent.height
                    visible: row.here
                    color: Theme.accent
                }
            }
            contentItem: Item {
                Text {
                    id: time
                    x: 15
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(64 * Theme.scale)
                    text: Theme.clock(row.modelData.start)
                    color: Theme.sub
                    font.pixelSize: Theme.smallSize
                    font.features: { "tnum": 1 }
                }
                Text {
                    anchors.left: time.right
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.text
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                    elide: Text.ElideRight
                }
            }
        }
    }
}
