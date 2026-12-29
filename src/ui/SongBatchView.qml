pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 一覧に出している並びを、タブで開かずにまとめて変換する。閉じても、変換は続く
Rectangle {
    id: view

    required property var playlist // PlaylistModel
    property string name: ""
    signal closed

    color: Theme.ground
    Keys.onEscapePressed: closed()

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 8
            Layout.topMargin: 10
            Layout.bottomMargin: 10
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: qsTr("まとめて変換")
                    color: Theme.ink
                    font.pixelSize: Theme.titleSize
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                Text {
                    Layout.fillWidth: true
                    text: view.name + "　" + qsTr("%1 曲　%2").arg(view.playlist.count).arg(Theme.clock(view.playlist.duration))
                    textFormat: Text.PlainText
                    color: Theme.sub
                    font.pixelSize: Theme.textSize
                    elide: Text.ElideRight
                }
            }
            FlatButton {
                text: qsTr("閉じる")
                glyph: "M7 7l10 10M17 7L7 17"
                onClicked: view.closed()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

        ListView {
            id: rows
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Theme.row * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.playlist
            ScrollBar.vertical: ListBar {}
            delegate: Rectangle {
                id: song
                required property int index
                required property string title
                required property string note
                required property bool missing
                required property bool selected
                required property int job
                required property real progress
                required property real duration
                width: rows.width
                height: Theme.row
                color: selected ? Theme.chosen : hover.hovered ? Theme.surface : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: title
                HoverHandler { id: hover }
                // 押すごとに、選ぶ・外す。「選んだ曲だけ」で使う
                TapHandler { onTapped: view.playlist.select(song.index, Qt.ControlModifier) }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: Theme.listBar + 4
                    spacing: Theme.gap
                    Text {
                        Layout.fillWidth: true
                        text: song.missing ? song.title + "　" + qsTr("ファイルが見つかりません")
                            : song.note ? song.title + "　" + song.note : song.title
                        textFormat: Text.PlainText
                        color: song.job === 4 ? Theme.danger : song.missing ? Theme.sub : Theme.ink
                        font.pixelSize: Theme.textSize
                        elide: Text.ElideRight
                    }
                    Text {
                        text: song.job === 2 ? Math.round(song.progress * 100) + "%"
                            : song.job > 0 ? ["", qsTr("待ち"), "", qsTr("済み"), qsTr("失敗"), qsTr("止めた")][song.job]
                            : song.duration > 0 ? Theme.clock(song.duration) : ""
                        color: song.job === 4 ? Theme.danger : song.job === 2 ? Theme.ink : Theme.sub
                        font.pixelSize: Theme.smallSize
                        font.features: { "tnum": 1 }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width * song.progress
                    height: 2
                    color: Theme.ink
                    visible: song.job === 2
                }
            }
        }
        EncodePanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            Layout.preferredHeight: Math.min(implicitHeight, view.height * 0.7)
            Layout.maximumHeight: implicitHeight
            playlist: view.playlist
            onClosed: view.closed()
        }
    }
}
