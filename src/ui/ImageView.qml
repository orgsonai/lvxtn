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
    // 自分で大きく拡大した時は、1 つ 1 つの点が見えるようにする。AI で描き直す時は、そちらを出し続ける
    readonly property bool dots: look.percent >= 400 && !look.fitted && !(ai && aiWorks && !moving)
    // 同じ場所のファイルの中身が替わった（上書きで保存した）
    function reload() {
        better = ""
        closePath = ""
        picture.again = true
        picture.again = false
    }
    // AI で描き直したもの。できたら、同じ位置と大きさのまま入れ替える
    required property var enhancer
    property bool ai: false
    property bool aiWorks: enhancer?.works() ?? false
    property bool plain: false // 見比べるために、描き直す前を出す
    property url better: ""
    onAiChanged: {
        findBetter()
        closer.restart()
    }
    onBetterChanged: closer.restart()
    // 拡大して見ている所だけの、もっと細かいもの
    property bool closeUps: false
    property string closePath: ""
    property rect closePart
    property url closeSource: ""
    function askCloseUp() {
        const on = closeUps && ai && !moving && !dots && picture.status === Image.Ready && picture.width > 0
        // 回っていても、絵の側から見た範囲になる
        const seen = picture.mapFromItem(view, 0, 0, view.width, view.height)
        const left = Math.max(0, seen.x / picture.width), top = Math.max(0, seen.y / picture.height)
        const right = Math.min(1, (seen.x + seen.width) / picture.width), bottom = Math.min(1, (seen.y + seen.height) / picture.height)
        if (!on || right <= left || bottom <= top) {
            if (closeUps)
                enhancer.closeUp("", Qt.rect(0, 0, 0, 0), 1, 1)
            return
        }
        const have = fine.status === Image.Ready ? fine.implicitWidth / picture.implicitWidth : 1
        enhancer.closeUp(picture.path, Qt.rect(look.flipH ? 1 - right : left, look.flipV ? 1 - bottom : top, right - left, bottom - top),
                         look.percent / 100, have)
    }
    Timer {
        id: closer
        interval: 350 // 動かしている間は待つ
        onTriggered: view.askCloseUp()
    }
    Connections {
        target: view.look
        function onChanged() { closer.restart() }
    }
    function findBetter() {
        better = ai && !moving && enhancer ? enhancer.ready(picture.path) : ""
    }
    Connections {
        target: view.enhancer
        function onFailed() { view.aiWorks = false }
        function onMade(path) {
            if (path === picture.path)
                view.findBetter()
        }
        function onCloseUpMade(path, place, part) {
            if (!view.closeUps || path !== picture.path)
                return
            view.closePath = path
            view.closePart = part
            view.closeSource = place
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
        closer.restart()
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
        Item {
            x: picture.x
            y: picture.y
            width: picture.width
            height: picture.height
            rotation: picture.rotation
            visible: view.ai && piece.status === Image.Ready && view.closePath === picture.path && !view.plain && !view.moving && !view.dots
            Image {
                id: piece
                x: (view.look.flipH ? 1 - view.closePart.x - view.closePart.width : view.closePart.x) * parent.width
                y: (view.look.flipV ? 1 - view.closePart.y - view.closePart.height : view.closePart.y) * parent.height
                width: view.closePart.width * parent.width
                height: view.closePart.height * parent.height
                mirror: picture.mirror
                mirrorVertically: picture.mirrorVertically
                source: view.closePath ? view.closeSource : ""
                cache: false
                mipmap: true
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
