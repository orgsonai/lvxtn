pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Lvxtn
import Lvxtn.Core

// 画面の上の右クリックのメニュー。中身は、出しているもの（動画・画像・曲・空のタブ・画像の編集中）で替わる。
// 項目は core/Actions の操作の名前を呼ぶだけで、名前も右に出すキーも Actions から引く。
// 設定でキーを変えれば、メニューの方もそのまま替わる
Item {
    id: root

    required property Actions actions
    property bool apart: false // 切り離した窓。一覧や横の欄など、その窓に無いものは出さない

    // 今の様子。チェックの印と、出すかどうかに使う
    property string kind: ""   // "" / video / disc / other / image / audio
    property bool editing: false
    property bool fullscreen: false
    property bool listShown: false
    property bool sliding: false
    property bool animated: false
    property bool shuffle: false
    property bool effectsOn: false
    property bool effectsRandom: false
    property bool split: false
    property bool canDetach: true
    property string tool: ""
    property var prefs: ({})

    signal run(string action)

    function open() {
        const menu = editing ? editMenu
                   : kind === "image" ? imageMenu
                   : kind === "video" || kind === "disc" || kind === "other" ? videoMenu
                   : kind === "audio" ? songMenu
                   : emptyMenu
        menu.popup()
    }
    readonly property bool opened: videoMenu.visible || imageMenu.visible || editMenu.visible || songMenu.visible || emptyMenu.visible

    // 割り当てを変えると、右に出すキーも替わる
    property int bindings: 0
    Connections {
        target: root.actions
        function onBindingsChanged() { root.bindings++ }
    }
    // キーがあればキーを、無ければマウスの割り当てを出す。右クリックそのものは出さない
    function keyOf(name: string): string {
        void bindings
        const all = actions.inputs(name).filter(i => i !== "MouseRight")
        const keys = all.filter(i => !i.includes("Mouse") && !i.includes("Wheel"))
        return keys.length > 0 ? actions.describe(keys[0]) : all.length > 0 ? actions.describe(all[0]) : ""
    }
    // 「拡大（動画）」の（動画）のように、メニューの中では分かり切っている後ろの括弧を外す
    function trimmed(label: string): string {
        return label.replace(/\s*[（(][^（()）]*[）)]\s*$/, "")
    }

    // 操作 1 つ
    component Act: MenuItem {
        id: act
        required property string name
        property string words: "" // 操作の名前の代わりに出す（入 / 切を印で見せる時）
        property bool trim: false
        property bool shown: true
        visible: shown
        height: shown ? implicitHeight : 0
        text: words !== "" ? words : trim ? root.trimmed(root.actions.label(name)) : root.actions.label(name)
        onTriggered: root.run(name)
        contentItem: Item {
            readonly property real mark: act.checkable ? act.indicator.width + act.spacing : 0 // チェックの印の分
            implicitWidth: mark + label.implicitWidth + (key.text !== "" ? key.implicitWidth + 32 : 0)
            implicitHeight: Math.max(label.implicitHeight, key.implicitHeight)
            Text {
                id: label
                anchors.left: parent.left
                anchors.leftMargin: parent.mark
                anchors.right: key.left
                anchors.rightMargin: key.text !== "" ? 32 : 0
                anchors.verticalCenter: parent.verticalCenter
                text: act.text
                textFormat: Text.PlainText
                font: act.font
                color: act.enabled ? Theme.ink : Theme.sub
                elide: Text.ElideRight
            }
            Text {
                id: key
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: root.keyOf(act.name)
                textFormat: Text.PlainText
                font.pixelSize: Theme.smallSize
                color: Theme.sub
            }
        }
    }
    // 一番長い名前に合わせた幅にする
    component Sheet: Menu {
        id: sheet
        width: {
            let widest = 200
            for (let i = 0; i < count; ++i) {
                const item = itemAt(i)
                if (item && item.visible)
                    widest = Math.max(widest, item.implicitWidth)
            }
            return Math.min(widest + leftPadding + rightPadding, 640)
        }
    }
    component Line: MenuSeparator {
        property bool shown: true
        visible: shown
        height: shown ? implicitHeight : 0
    }
    // 動画・ディスク
    Sheet {
        id: videoMenu
        Act { name: "video.toggle"; trim: true }
        Act { name: "video.restart" }
        Act { name: "video.discMenu"; shown: root.kind === "disc" && !root.apart }
        Act { name: "playlist.addNow"; words: qsTr("今のプレイリストに足す"); shown: root.kind !== "disc" && !root.apart }
        Line {}
        Sheet {
            title: qsTr("速さとコマ送り")
            Act { name: "video.slower" }
            Act { name: "video.faster" }
            Act { name: "video.normalSpeed" }
            Line {}
            Act { name: "video.nextFrame" }
            Act { name: "video.previousFrame" }
        }
        Sheet {
            title: qsTr("繰り返し")
            Act { name: "play.repeat" }
            Act { name: "video.loopPoints" }
            Act { name: "video.loopSection" }
            Act { name: "loop.clear" }
        }
        Sheet {
            title: qsTr("区切り")
            Act { name: "video.sections"; shown: !root.apart }
            Act { name: "video.nextSection" }
            Act { name: "video.previousSection" }
            Act { name: "video.addSection" }
        }
        Sheet {
            title: qsTr("字幕と音声")
            Act { name: "video.tracks"; shown: !root.apart }
            Act { name: "video.nextSubtitle" }
            Act { name: "video.nextAudio" }
            Act { name: "video.subtitleEarlier" }
            Act { name: "video.subtitleLater" }
        }
        Sheet {
            title: qsTr("見え方")
            Act { name: "video.zoomIn"; trim: true }
            Act { name: "video.zoomOut"; trim: true }
            Act { name: "video.fit"; trim: true }
            Act { name: "video.actual"; trim: true }
            Act { name: "video.centre"; trim: true }
            Line {}
            Act { name: "video.rotateRight"; trim: true }
            Act { name: "video.rotateLeft"; trim: true }
            Act { name: "video.flipH"; trim: true }
            Act { name: "video.flipV"; trim: true }
            Act { name: "video.aspect" }
            Line {}
            Act { name: "video.reset"; trim: true }
        }
        Sheet {
            title: qsTr("高画質化")
            Act { name: "video.enhance"; words: qsTr("輪郭を整える"); checkable: true; checked: root.prefs["video.enhance"] ?? false; shown: !root.apart }
            Act { name: "video.ai"; words: qsTr("AI で細かく描き直す"); checkable: true; checked: root.prefs["video.ai"] ?? false }
            Act { name: "video.aiKind" }
        }
        Line {}
        Act { name: "color.open"; shown: !root.apart }
        Act { name: "sound.open"; shown: !root.apart }
        Act { name: "shot.seen" }
        Act { name: "shot.original" }
        Line {}
        Act { name: "window.fullscreen"; words: qsTr("全画面"); checkable: true; checked: root.fullscreen }
        Act { name: "view.list"; words: qsTr("一覧"); checkable: true; checked: root.listShown; shown: !root.apart }
        Act { name: "tab.detach"; words: root.apart ? qsTr("タブに戻す") : qsTr("別の窓にする"); shown: root.canDetach }
        Act { name: "tab.close" }
    }

    // 画像
    Sheet {
        id: imageMenu
        Act { name: "image.next" }
        Act { name: "image.previous" }
        Act { name: "image.slideshow"; words: qsTr("スライドショー"); checkable: true; checked: root.sliding; shown: !root.apart }
        Act { name: "image.animate"; shown: root.animated }
        Line {}
        Sheet {
            title: qsTr("見え方")
            Act { name: "image.zoomIn"; trim: true }
            Act { name: "image.zoomOut"; trim: true }
            Act { name: "image.fit" }
            Act { name: "image.actual" }
            Act { name: "image.centre" }
            Line {}
            Act { name: "image.rotateRight" }
            Act { name: "image.rotateLeft" }
            Act { name: "image.flipH" }
            Act { name: "image.flipV" }
            Line {}
            Act { name: "image.reset" }
        }
        Sheet {
            title: qsTr("並べ方")
            Act { name: "image.spread" }
            Act { name: "image.pageWay" }
            Act { name: "image.nextOne"; shown: !root.apart }
            Act { name: "image.previousOne"; shown: !root.apart }
        }
        Sheet {
            title: qsTr("高画質化")
            Act { name: "image.enhance"; words: qsTr("輪郭を整える"); checkable: true; checked: root.prefs["image.enhance"] ?? false; shown: !root.apart }
            Act { name: "image.ai"; words: qsTr("AI で細かく描き直す"); checkable: true; checked: root.prefs["image.ai"] ?? false }
            Act { name: "image.aiKind" }
        }
        Line {}
        Act { name: "edit.open"; shown: !root.apart }
        Act { name: "image.batch"; shown: !root.apart }
        Act { name: "color.open"; shown: !root.apart }
        Act { name: "shot.seen" }
        Line {}
        Act { name: "window.fullscreen"; words: qsTr("全画面"); checkable: true; checked: root.fullscreen }
        Act { name: "view.list"; words: qsTr("一覧"); checkable: true; checked: root.listShown; shown: !root.apart }
        Act { name: "tab.detach"; words: root.apart ? qsTr("タブに戻す") : qsTr("別の窓にする"); shown: root.canDetach }
        Act { name: "tab.close" }
    }

    // 画像の編集中
    Sheet {
        id: editMenu
        Act { name: "edit.undo" }
        Act { name: "edit.redo" }
        Line {}
        Act { name: "edit.crop"; checkable: true; checked: root.tool === "crop" }
        Act { name: "edit.text"; checkable: true; checked: root.tool === "text" }
        Act { name: "edit.line"; checkable: true; checked: root.tool === "line" }
        Act { name: "edit.arrow"; checkable: true; checked: root.tool === "arrow" }
        Act { name: "edit.blur"; checkable: true; checked: root.tool === "blur" }
        Act { name: "edit.mosaic"; checkable: true; checked: root.tool === "mosaic" }
        Act { name: "edit.remove" }
        Line {}
        Sheet {
            title: qsTr("向き")
            Act { name: "edit.rotateRight"; trim: true }
            Act { name: "edit.rotateLeft"; trim: true }
            Act { name: "edit.flipH"; trim: true }
            Act { name: "edit.flipV"; trim: true }
            Act { name: "edit.tiltLeft" }
            Act { name: "edit.tiltRight" }
        }
        Sheet {
            title: qsTr("見え方")
            Act { name: "edit.zoomIn"; trim: true }
            Act { name: "edit.zoomOut"; trim: true }
            Act { name: "edit.fit"; trim: true }
        }
        Line {}
        Act { name: "edit.save" }
        Act { name: "edit.close" }
    }

    // 音楽のタブ
    Sheet {
        id: songMenu
        Act { name: "music.toggle" }
        Act { name: "music.next" }
        Act { name: "music.previous" }
        Act { name: "music.shuffle"; words: qsTr("シャッフル"); checkable: true; checked: root.shuffle }
        Act { name: "play.repeat" }
        Act { name: "playlist.addNow"; words: qsTr("今のプレイリストに足す") }
        Line {}
        Act { name: "view.lyrics" }
        Act { name: "lyrics.make" }
        Act { name: "song.edit" }
        Line {}
        Sheet {
            title: qsTr("エフェクト")
            Act { name: "effect.toggle"; words: qsTr("エフェクトを流す"); checkable: true; checked: root.effectsOn }
            Act { name: "effect.next" }
            Act { name: "effect.previous" }
            Act { name: "effect.random"; words: qsTr("ランダムに替える"); checkable: true; checked: root.effectsRandom }
            Line {}
            Act { name: "effect.open" }
        }
        Act { name: "sound.open" }
        Line {}
        Act { name: "window.fullscreen"; words: qsTr("全画面"); checkable: true; checked: root.fullscreen }
        Act { name: "view.list"; words: qsTr("一覧"); checkable: true; checked: root.listShown }
        Act { name: "tab.close" }
    }

    // 何も開いていないタブ
    Sheet {
        id: emptyMenu
        Act { name: "file.open" }
        Act { name: "file.openPlace" }
        Act { name: "file.openDisc" }
        Line {}
        Act { name: "tab.new" }
        Act { name: "tab.reopen" }
        Act { name: "tab.close" }
        Line {}
        Act { name: "window.fullscreen"; words: qsTr("全画面"); checkable: true; checked: root.fullscreen }
        Act { name: "view.list"; words: qsTr("一覧"); checkable: true; checked: root.listShown }
        Act { name: "settings.open" }
    }
}
