import QtQuick
import QtQuick.Controls.Basic
import Lvxtn

// 一覧の送りの棒。いつも見えていて、つかむ所を広く取る。ホイールで動く量もここで決める。
// 行の右側は、この幅（Theme.listBar）だけ空けておく
ScrollBar {
    id: bar

    readonly property Flickable list: parent as Flickable

    visible: size < 1 // 全部見えている時は出さない
    width: Theme.listBar
    padding: 0
    minimumSize: height > 0 ? Math.min(0.5, 48 / height) : 0 // 長い一覧でも、つかめる長さを残す

    contentItem: Item {
        implicitWidth: Theme.listBar
        Rectangle {
            // 右の端は、一覧の幅を変える所と重なるので、少し左に寄せる
            anchors.right: parent.right
            anchors.rightMargin: 4
            width: bar.hovered || bar.pressed ? 10 : 6
            height: parent.height
            color: bar.pressed ? Theme.ink : Theme.sub
            opacity: bar.hovered || bar.pressed ? 1 : 0.6
        }
    }

    // マウスのホイールだけを受ける。機器の種類は当てにならない（Wayland では、マウスもタッチパッドと言って来る）ので、
    // 動いた長さが点で届くかどうかで見分ける。点で届くタッチパッドは、指の動きどおりに送る元の作りに任せる
    MouseArea {
        parent: bar.list
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: event => {
            if (event.pixelDelta.y !== 0 || event.angleDelta.y === 0 || event.modifiers !== Qt.NoModifier) {
                event.accepted = false
                return
            }
            const list = bar.list
            const top = list.originY
            const bottom = Math.max(top, top + list.contentHeight - list.height)
            const from = glide.running ? glide.to : list.contentY
            // 1 目盛りで送る量。低い一覧では、見ていない行を飛ばさない
            const step = Math.min(Theme.wheelStep, list.height * 0.8)
            glide.stop()
            glide.from = list.contentY
            glide.to = Math.max(top, Math.min(bottom, from - event.angleDelta.y / 120 * step))
            glide.start()
        }
    }
    NumberAnimation {
        id: glide
        target: bar.list
        property: "contentY"
        duration: Theme.fade
        easing.type: Easing.OutQuad
    }
    onPressedChanged: halt()
    function halt() { glide.stop() } // 送りかけていたら、そこで止める
}
