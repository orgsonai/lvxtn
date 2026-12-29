import QtQuick
import Lvxtn

// 閉じる前の確認。下の帯のすぐ上に出す。Esc と「やめる」の側で、何もせずに戻る
Rectangle {
    id: strip

    property string text: ""
    property string stay: qsTr("やめる")
    property string go: qsTr("閉じる")
    property bool needed: true // 確かめる理由が無くなったら偽。そのまま消える
    property bool asking: false
    property bool confirmed: false // 閉じると答えた
    signal accepted
    signal stayed // 戻った。前の所へフォーカスを返す

    function ask() {
        asking = true
        stayButton.forceActiveFocus()
    }
    function cancel() {
        asking = false
        stayed()
    }

    height: buttons.implicitHeight + 20
    visible: asking && needed
    onVisibleChanged: {
        if (!visible && asking && !needed)
            Qt.callLater(cancel) // visible を決めている途中で、その元の asking は変えられない
    }
    color: Theme.surface
    Keys.onEscapePressed: cancel()
    // 下の画面へクリックやホイールを通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    Rectangle { width: parent.width; height: 1; color: Theme.line }
    Flow {
        id: buttons
        anchors.verticalCenter: parent.verticalCenter
        x: 16
        width: parent.width - 32
        spacing: Theme.gap
        Text {
            width: Math.min(implicitWidth, parent.width)
            height: Math.max(implicitHeight, Theme.target)
            verticalAlignment: Text.AlignVCenter
            text: strip.text
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.textSize
            wrapMode: Text.Wrap
        }
        FlatButton {
            id: stayButton
            text: strip.stay
            framed: true
            onClicked: strip.cancel()
        }
        FlatButton {
            text: strip.go
            onClicked: {
                strip.confirmed = true
                strip.asking = false
                strip.accepted()
            }
        }
    }
}
