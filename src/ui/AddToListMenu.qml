import QtQuick
import QtQuick.Controls.Basic

// 「プレイリストに足す」の中身。今のプレイリスト、残してあるもの、新しく作るもの
Menu {
    id: menu

    required property var session
    property var paths: []
    property var lists: []

    title: qsTr("プレイリストに足す")
    MenuItem {
        text: qsTr("今のプレイリスト")
        onTriggered: menu.session.addToList(menu.paths)
    }
    MenuItem {
        text: qsTr("新しいプレイリスト")
        onTriggered: menu.session.addToPlaylist("", menu.paths)
    }
    Instantiator {
        model: menu.lists
        delegate: MenuItem {
            required property var modelData
            text: modelData.name
            onTriggered: menu.session.addToPlaylist(modelData.path, menu.paths)
        }
        onObjectAdded: (index, object) => menu.insertItem(index + 2, object as MenuItem)
        onObjectRemoved: (index, object) => menu.removeItem(object as MenuItem)
    }
}
