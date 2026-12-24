import QtQuick
import QtQuick.Window
import Lvxtn

// 画像を出す。次の絵が読めるまで、前の絵を残す
Item {
    id: view

    property url source
    required property var look       // ImageState。タブが持つので、ほかのタブへ行っても残る
    property url shownBefore: ""    // look がどの絵のものか
    required property var tint       // ColorState
    property bool colored: false
    // 同じ場所のファイルの中身が替わった（上書きで保存した）
    function reload() {
        picture.again = true
        picture.again = false
    }
    signal showed(url source)
    signal broken

    // 動く画像なら AnimatedPicture、そうでなければ null
    readonly property AnimatedPicture animation: moving ? film : null
    property bool moving: false
    onSourceChanged: decide()
    Component.onCompleted: decide()
    function decide() {
        moving = film.moves(source)
        film.source = moving ? source : ""
    }
    function arrived(size) {
        if (String(shownBefore) !== String(source))
            look.reset()
        look.content = size
        showed(source)
    }

    clip: true

    Binding { target: view.look; property: "view"; value: Qt.size(view.width, view.height) }
    Binding { target: view.look; property: "pixelRatio"; value: Screen.devicePixelRatio }

    // 絵そのものは拡大すると巨大になるので、色は窓の大きさの面にかける
    Item {
        anchors.fill: parent
        layer.enabled: view.colored
        layer.effect: ColorLayer { tint: view.tint }

        Image {
            id: picture
            x: view.look.centre.x - width / 2
            y: view.look.centre.y - height / 2
            width: view.look.size.width
            height: view.look.size.height
            rotation: view.look.rotation
            mirror: view.look.flipH
            mirrorVertically: view.look.flipV
            visible: !view.moving
            property bool again: false
            source: view.moving || again ? "" : view.source
            asynchronous: true
            autoTransform: true // 撮った向きに合わせる
            retainWhileLoading: true
            cache: false
            // 写真に入っている色の決まり（Display P3 や Adobe RGB）を、画面の標準の色に直す
            colorSpace.namedColorSpace: ColorSpace.SRgb
            mipmap: true
            smooth: view.look.percent < 400 // 大きくした時は、1 つ 1 つの点が見えるようにする
            onStatusChanged: {
                if (status === Image.Ready && !view.moving)
                    view.arrived(Qt.size(implicitWidth, implicitHeight))
                else if (status === Image.Error)
                    view.broken()
            }
        }
        AnimatedPicture {
            id: film
            x: view.look.centre.x - width / 2
            y: view.look.centre.y - height / 2
            width: view.look.size.width
            height: view.look.size.height
            rotation: view.look.rotation
            mirrorH: view.look.flipH
            mirrorV: view.look.flipV
            smooth: view.look.percent < 400
            visible: view.moving
            onReady: size => view.arrived(size)
        }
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
