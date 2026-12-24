import QtQuick
import Lvxtn

// 画像を窓に合わせて出す。次の絵が読めるまで、前の絵を残す
Item {
    id: view

    property url source

    Image {
        id: picture
        anchors.fill: parent
        source: view.source
        asynchronous: true
        autoTransform: true // 撮った向きに合わせる
        retainWhileLoading: true
        cache: false
        fillMode: Image.PreserveAspectFit
        mipmap: true
    }
    Text {
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 48)
        visible: picture.status === Image.Error
        text: qsTr("この画像は開けません。壊れているか、まだ対応していない形式です。")
        color: Theme.danger
        font.pixelSize: Theme.textSize
        wrapMode: Text.Wrap
    }
}
