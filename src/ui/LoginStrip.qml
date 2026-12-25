import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// NAS の名前とパスワードを聞く帯。答えなくても再生は続く
Rectangle {
    id: strip

    property string host: ""
    property bool again: false
    signal answered(host: string, user: string, password: string)
    signal done

    function ask(where: string, name: string, wrong: bool) {
        host = where
        again = wrong
        if (name !== "" || !wrong)
            user.text = name
        password.text = ""
        ;(user.text === "" ? user : password).forceActiveFocus()
    }
    function send() {
        const where = host
        host = ""
        answered(where, user.text, password.text)
        password.text = ""
        done()
    }
    function leave() {
        host = ""
        password.text = ""
        done()
    }

    visible: host !== ""
    color: Theme.surface
    implicitHeight: rows.implicitHeight + 24

    Rectangle { width: parent.width; height: 1; color: Theme.line }
    ColumnLayout {
        id: rows
        x: 16
        y: 12
        width: parent.width - 32
        spacing: 8
        Text {
            Layout.fillWidth: true
            text: strip.again ? qsTr("%1 の名前かパスワードが違います。").arg(strip.host)
                              : qsTr("%1 の名前とパスワードを入れると、先の分を速く確保できます。閉じるまでだけ覚えます。").arg(strip.host)
            textFormat: Text.PlainText
            color: Theme.ink
            font.pixelSize: Theme.textSize
            wrapMode: Text.Wrap
        }
        GridLayout {
            Layout.fillWidth: true
            columns: strip.width > 560 ? 4 : 2
            Field {
                id: user
                Layout.fillWidth: true
                placeholderText: qsTr("名前")
                Accessible.name: placeholderText
                onAccepted: password.forceActiveFocus()
                Keys.onEscapePressed: strip.leave()
            }
            Field {
                id: password
                Layout.fillWidth: true
                placeholderText: qsTr("パスワード")
                Accessible.name: placeholderText
                echoMode: TextInput.Password
                onAccepted: strip.send()
                Keys.onEscapePressed: strip.leave()
            }
            FlatButton {
                text: qsTr("つなぐ")
                onClicked: strip.send()
            }
            FlatButton {
                text: qsTr("このまま見る")
                onClicked: strip.leave()
            }
        }
    }
}
