import QtQuick
import QtQuick.Window
import Lvxtn

// 画像を出す。次の絵が読めるまで、前の絵を残す
Item {
    id: view

    property url source
    property string page: "" // 出すもの。2 枚を並べる時は、source と次の画像をつないだ名前
    required property var look       // ImageState。タブが持つので、ほかのタブへ行っても残る
    property url shownBefore: ""    // look がどの絵のものか
    required property var tint       // ColorState
    property bool colored: false
    property bool enhance: false // 大きくして見る時に、輪郭を整える
    // 自分で大きく拡大した時は、1 つ 1 つの点が見えるようにする
    readonly property bool dots: look.percent >= 400 && !look.fitted
    // 同じ場所のファイルの中身が替わった（上書きで保存した）
    function reload() {
        better = ""
        picture.again = true
        picture.again = false
    }
    // AI で描き直したもの。できたら、同じ位置と大きさのまま入れ替える
    required property var enhancer
    property bool ai: false
    property bool plain: false // 見比べるために、描き直す前を出す
    property url better: ""
    onAiChanged: findBetter()
    function findBetter() {
        better = ai && !moving && enhancer ? enhancer.ready(picture.path) : ""
    }
    Connections {
        target: view.enhancer
        function onMade(path) {
            if (path === picture.path)
                view.findBetter()
        }
    }
    property bool keepLook: false // 次の絵でも、拡大や向きをそのままにする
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
        if (!keepLook && String(shownBefore) !== String(source))
            look.reset()
        look.content = size
        findBetter() // 先に作ってあれば、すぐ出す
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
            visible: !view.moving && !raised.visible && !fine.visible
            property bool again: false
            readonly property string path: view.page ? view.page : view.source.toString() ? decodeURIComponent(view.source.toString().replace(/^file:\/\//, "")) : ""
            source: view.moving || again || !path ? "" : "image://picture/" + encodeURIComponent(path)
            asynchronous: true
            retainWhileLoading: true
            cache: false
            mipmap: true
            smooth: !view.dots
            onStatusChanged: {
                if (status === Image.Ready && !view.moving)
                    view.arrived(Qt.size(implicitWidth, implicitHeight))
                else if (status === Image.Error)
                    view.broken()
            }
        }
        ShaderEffect {
            id: raised
            x: picture.x
            y: picture.y
            width: picture.width
            height: picture.height
            rotation: picture.rotation
            visible: view.enhance && !fine.visible && !view.moving && !view.dots && view.look.percent > 101 && picture.implicitWidth > 0
            property var source: picture
            property size pixels: Qt.size(picture.implicitWidth, picture.implicitHeight)
            property size flip: Qt.size(view.look.flipH ? 1 : 0, view.look.flipV ? 1 : 0)
            fragmentShader: "qrc:/qt/qml/Lvxtn/src/shaders/upscale.frag.qsb"
        }
        Image {
            id: fine
            x: picture.x
            y: picture.y
            width: picture.width
            height: picture.height
            rotation: picture.rotation
            mirror: picture.mirror
            mirrorVertically: picture.mirrorVertically
            visible: status === Image.Ready && !view.plain && !view.moving && !view.dots
            source: view.better
            asynchronous: true
            cache: false
            mipmap: true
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
            smooth: !view.dots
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
