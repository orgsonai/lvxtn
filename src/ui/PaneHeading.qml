pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 欄の見出し
ColumnLayout {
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
