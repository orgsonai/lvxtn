import QtQuick
import Lvxtn

// 欄の見出しに付けると、そこを引いて欄を動かせる。見出しの中のボタンは、そのまま押せる
// （見出しの上に受け皿を重ねると、ボタンのクリックまで取ってしまう）
DragHandler {
    id: grip

    required property Placer placer
    property point at: centroid.scenePosition
    property point last

    target: null
    enabled: placer !== null && placer.movable && !placer.sheet
    dragThreshold: 6 // 中のスクロールより先に始める
    // 中のボタンを押している時は取らない。押したまま手がぶれても、クリックになるように
    grabPermissions: PointerHandler.CanTakeOverFromHandlersOfDifferentType
    onActiveChanged: {
        if (active) {
            last = centroid.scenePressPosition
            placer.pointed = at
            placer.begin()
        } else if (placer.moving) {
            placer.finish(placer.near)
        }
    }
    onAtChanged: {
        if (!active || !placer.moving)
            return
        const box = placer.live
        placer.pointed = at
        placer.live = placer.kept(Qt.rect(box.x + at.x - last.x, box.y + at.y - last.y, box.width, box.height))
        last = at
    }
}
