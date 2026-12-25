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
            required property int tabId
            required property int split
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
                property int over: 0 // 重ねているタブ
                onOverChanged: strip.overId = over
                onActiveChanged: {
                    if (active) {
                        strip.carriedKind = tab.kind
                        strip.carried = tab.tabId
                        return
                    }
                    const id = strip.carried
                    const target = over
                    over = 0
                    strip.carried = 0
                    if (strip.pulling) {
                        strip.landed(id)
                        strip.pulling = false
                        return
                    }
                    if (target !== 0)
                        strip.session.splitTabs(id, target, 1)
                    strip.session.activateId(id)
                }
                onCentroidChanged: {
                    if (!active)
                        return
                    strip.pulling = centroid.position.y > tab.height * 1.5
                    if (strip.pulling) {
                        over = 0
                        strip.carriedAt(centroid.scenePosition)
                        return
                    }
                    const x = tab.mapToItem(list.contentItem, centroid.position.x, 1).x
                    const to = list.indexAt(x, 1)
                    const other = to >= 0 && to !== tab.index ? list.itemAtIndex(to) : null
                    if (!other) {
                        over = 0
                        return
                    }
                    // 真ん中に重ねると並べる。通り過ぎると、順番が入れ替わる
                    const part = (x - other.x) / other.width
                    over = part > 0.25 && part < 0.75 ? other["tabId"] : 0 // qmllint disable missing-property
                    if (over === 0 && (to > tab.index ? part >= 0.75 : part <= 0.25))
                        strip.session.moveTab(tab.index, to)
                }
            }

            // 一緒に見えているタブの印
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 2
                visible: tab.split !== 0
                color: tab.here ? Theme.ink : tab.split === strip.session.split ? Theme.sub : Theme.line
            }
            Rectangle {
                anchors.fill: parent
                z: 1
                visible: strip.overId === tab.tabId
                color: Qt.alpha(Theme.ink, 0.2)
                border.width: 2
                border.color: Theme.ink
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

    // 引いているタブ
    property int carried: 0
    property string carriedKind: ""
    property bool pulling: false // 列の外まで引き出している
    property int overId: 0       // 重ねている相手
    signal carriedAt(point at)   // 窓の中での位置
    signal landed(int id)
    Rectangle {
        visible: strip.overId !== 0
        y: strip.height + 8
        x: 16
        z: 1
        width: pullText.width + 24
        height: pullText.height + 16
        color: Theme.surface
        border.color: Theme.line
        Text {
            id: pullText
            anchors.centerIn: parent
            text: qsTr("離すと、この 2 つを並べて見ます")
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
    }
    Menu {
        id: menu
        MenuItem { text: qsTr("右のタブと左右に並べる"); onTriggered: strip.run("split.right") }
        MenuItem { text: qsTr("右のタブと上下に並べる"); onTriggered: strip.run("split.down") }
        MenuItem {
            text: qsTr("左右と上下を入れ替える")
            visible: strip.session.split !== 0
            height: visible ? implicitHeight : 0
            onTriggered: strip.run("split.turn")
        }
        MenuItem {
            text: qsTr("分割から外す")
            visible: strip.session.split !== 0
            height: visible ? implicitHeight : 0
            onTriggered: strip.run("split.leave")
        }
        MenuItem {
            text: qsTr("分割を全部やめる")
            visible: strip.session.split !== 0
            height: visible ? implicitHeight : 0
            onTriggered: strip.run("split.end")
        }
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
