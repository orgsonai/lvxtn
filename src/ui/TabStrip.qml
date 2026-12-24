pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// タブの列。種類で分けず、名前だけを並べる
Rectangle {
    id: strip

    required property var session
    signal run(string action)

    implicitHeight: Theme.row
    color: Theme.ground

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: buttons.left
        height: parent.height
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: strip.session
        currentIndex: strip.session.current
        highlightFollowsCurrentItem: false
        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

        delegate: Rectangle {
            id: tab

            required property int index
            required property string title
            required property bool sounding
            required property bool apart
            required property string kind
            readonly property bool here: index === strip.session.current

            visible: !apart
            width: apart ? 0 : Math.max(96, Math.min(200, list.width / Math.max(1, strip.session.stripCount)))
            height: list.height
            color: here ? Theme.raised : hover.hovered ? Theme.surface : "transparent"
            Accessible.role: Accessible.PageTab
            Accessible.name: title

            HoverHandler { id: hover }
            TapHandler {
                onTapped: strip.session.activate(tab.index)
            }
            TapHandler {
                acceptedButtons: Qt.MiddleButton
                onTapped: strip.session.close(tab.index)
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: {
                    strip.session.activate(tab.index)
                    menu.popup()
                }
            }
            DragHandler {
                id: drag
                target: null
                // 列から下へ引き出して離すと、別の窓になる
                property bool out: false
                onActiveChanged: {
                    if (active) {
                        out = false
                        strip.session.activate(tab.index)
                    } else if (out) {
                        out = strip.pulling = false
                        strip.run("tab.detach")
                    }
                }
                onCentroidChanged: {
                    if (!active)
                        return
                    out = (tab.kind === "video" || tab.kind === "image") && centroid.position.y > tab.height * 2
                    strip.pulling = out
                    if (out)
                        return
                    const point = tab.mapToItem(list.contentItem, centroid.position.x, 1)
                    const to = list.indexAt(point.x, 1)
                    if (to >= 0 && to !== tab.index)
                        strip.session.moveTab(tab.index, to)
                }
            }

            Text {
                anchors.left: parent.left
                anchors.right: closer.left
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                text: tab.title
                textFormat: Text.PlainText
                color: tab.sounding ? Theme.accent : tab.here ? Theme.ink : Theme.sub
                font.pixelSize: Theme.textSize
                elide: Text.ElideMiddle
            }
            FlatButton {
                id: closer
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 36
                visible: tab.here || hover.hovered
                text: qsTr("閉じる")
                glyph: "M8 8l8 8M16 8l-8 8"
                focusPolicy: Qt.NoFocus
                onClicked: strip.session.close(tab.index)
            }
            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: Theme.line
            }
        }
    }

    property bool pulling: false // タブを引き出している
    Rectangle {
        visible: strip.pulling && list.currentItem !== null
        y: strip.height + 8
        x: 16
        width: pullText.width + 24
        height: pullText.height + 16
        color: Theme.surface
        border.color: Theme.line
        Text {
            id: pullText
            anchors.centerIn: parent
            text: qsTr("離すと、別の窓になります")
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
    }
    Menu {
        id: menu
        MenuItem {
            text: qsTr("別の窓にする")
            visible: ["video", "image"].includes(strip.session.kind)
            height: visible ? implicitHeight : 0
            onTriggered: strip.run("tab.detach")
        }
        MenuItem { text: qsTr("タブを閉じる"); onTriggered: strip.run("tab.close") }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        FlatButton {
            text: qsTr("新しいタブ")
            glyph: "M12 6v12M6 12h12"
            onClicked: strip.run("tab.new")
        }
        FlatButton {
            text: qsTr("一覧")
            onClicked: strip.run("view.list")
        }
        FlatButton {
            text: qsTr("設定")
            glyph: "M4 7h9M17 7h3M4 17h3M11 17h9M13 7a2 2 0 1 0 4 0a2 2 0 1 0-4 0M7 17a2 2 0 1 0 4 0a2 2 0 1 0-4 0"
            onClicked: strip.run("settings.open")
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.line
    }

    DropArea {
        anchors.fill: parent
        onDropped: event => {
            if (event.hasUrls)
                strip.session.openUrls(event.urls, true)
        }
    }
}
