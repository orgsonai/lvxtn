pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Lvxtn

// ネットワークの場所を書く欄と、前に開いた場所
ColumnLayout {
    id: box

    required property var session
    signal done

    function begin() {
        visible = true
        place.forceActiveFocus()
        place.selectAll()
    }
    function go(text: string) {
        wrong.visible = !session.openPlace(text)
        if (wrong.visible)
            return
        visible = false
        done()
    }

    visible: false
    spacing: 0

    Field {
        id: place
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        placeholderText: "smb://nas/video"
        Accessible.name: qsTr("ネットワークの場所")
        onAccepted: box.go(text)
        Keys.onEscapePressed: {
            box.visible = false
            box.done()
        }
    }
    Text {
        id: wrong
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        Layout.topMargin: 4
        visible: false
        text: qsTr("smb://nas/video や https://… のように書いてください")
        color: Theme.danger
        font.pixelSize: Theme.smallSize
        wrapMode: Text.Wrap
    }
    Repeater {
        model: box.session.places
        delegate: RowLayout {
            id: row
            required property string modelData
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            spacing: 0
            FlatButton {
                Layout.fillWidth: true
                text: decodeURI(row.modelData)
                onClicked: box.go(row.modelData)
            }
            FlatButton {
                text: qsTr("この場所を忘れる")
                glyph: "M8 8l8 8M16 8l-8 8"
                onClicked: box.session.forgetPlace(row.modelData)
            }
        }
    }
    Item { implicitHeight: 8 }
}
