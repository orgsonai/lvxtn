import QtQuick
import QtQuick.Layouts
import Lvxtn

// 一覧の一番下。開いている側（フォルダか、出しているプレイリスト）にかけるシャッフルとリピート
ColumnLayout {
    id: row

    required property var session
    signal run(string action)

    spacing: 0
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    RowLayout {
        Layout.leftMargin: 6
        Layout.rightMargin: 6
        spacing: 0
        FlatButton {
            text: qsTr("シャッフル")
            on: row.session.shuffle
            Accessible.role: Accessible.CheckBox
            Accessible.checked: on
            onClicked: row.run("music.shuffle")
        }
        FlatButton {
            text: row.session.repeat === "one" ? qsTr("リピート 1") : qsTr("リピート")
            on: row.session.repeat !== "off"
            Accessible.role: Accessible.CheckBox
            Accessible.checked: on
            onClicked: row.run("play.repeat")
        }
    }
    Text {
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 14
        Layout.bottomMargin: 8
        text: row.session.rangeName
        textFormat: Text.PlainText
        color: Theme.sub
        font.pixelSize: Theme.smallSize
        elide: Text.ElideMiddle
    }
}
