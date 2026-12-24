pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Lvxtn

// 絵だけ、または文字だけのボタン。枠は、いちばん使う操作にだけ付ける
AbstractButton {
    id: button

    property string glyph: ""        // 24×24 の中に描く線（SVG のパス）
    property bool glyphFilled: false
    property bool framed: false
    property bool on: false          // 入り切りできる操作が、入っている

    implicitWidth: glyph ? Theme.target : label.implicitWidth + (framed ? 32 : 20)
    implicitHeight: Theme.target
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.4
    Accessible.name: text

    ToolTip.visible: glyph && hovered
    ToolTip.delay: 600
    ToolTip.text: text

    background: Rectangle {
        color: button.down ? Theme.line : button.hovered ? Theme.raised : "transparent"
        border.width: button.visualFocus ? 2 : button.framed ? 1 : 0
        border.color: button.visualFocus ? Theme.accent : Theme.sub
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: 24
            height: 2
            visible: button.on
            color: Theme.ink
        }
    }

    contentItem: Item {
        Text {
            id: label
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            visible: !button.glyph
            text: button.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: Theme.ink
            font.pixelSize: Theme.textSize
        }
        Shape {
            anchors.centerIn: parent
            width: 24
            height: 24
            visible: button.glyph
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: button.glyphFilled ? "transparent" : Theme.ink
                strokeWidth: button.glyphFilled ? -1 : 1.6
                fillColor: button.glyphFilled ? Theme.ink : "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: button.glyph }
            }
        }
    }
}
