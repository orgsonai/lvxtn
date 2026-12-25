import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 一覧の一番上。フォルダと、今のプレイリストを切り替える
RowLayout {
    id: tabs

    required property var session
    property bool listing: false // プレイリストを出している
    property Placer placer: null // 見出しを引いて動かす、置き場所
    signal picked(bool listing)

    spacing: 0
    Grip { placer: tabs.placer }
    FlatButton {
        text: qsTr("フォルダ")
        on: !tabs.listing
        Accessible.role: Accessible.PageTab
        onClicked: tabs.picked(false)
    }
    FlatButton {
        id: other
        text: tabs.session.list.count > 1 ? qsTr("プレイリスト %1").arg(tabs.session.list.count) : qsTr("プレイリスト")
        on: tabs.listing
        Accessible.role: Accessible.PageTab
        onClicked: tabs.picked(true)
        // フォルダの一覧から引いて来たものを、ここへ落としても足せる
        DropArea {
            id: drop
            anchors.fill: parent
            onDropped: event => {
                if (event.hasUrls)
                    tabs.session.addUrlsToList(event.urls)
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: drop.containsDrag
            color: "transparent"
            border.width: 2
            border.color: Theme.ink
        }
    }
    Item { Layout.fillWidth: true }
}
