pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Lvxtn

// 設定。変えるとすぐに効き、保存のボタンは無い
Rectangle {
    id: view

    required property var preferences
    required property var actions
    property var usage: () => "" // 先読みに使っている量。見ている間、時々聞き直す
    signal closed

    readonly property string keysSection: qsTr("キーとマウス")
    property string section: preferences.items[0].section
    property string message: ""
    property int revision: 0 // 割り当てが変わるたびに増える。下の表示を作り直すため
    readonly property bool wide: width >= 720
    readonly property string words: search.text.trim().toLowerCase()
    readonly property var sections: preferences.items.map(i => i.section)
        .filter((s, i, all) => all.indexOf(s) === i).concat([keysSection])

    // 出す行。探している間は、分け方に関係なく全部から選ぶ
    readonly property var rows: {
        const found = text => text.toLowerCase().includes(words)
        const settings = preferences.items
            .filter(i => words ? found(i.label + i.help + i.section + i.options.map(o => o.label).join(" "))
                               : i.section === section)
            .map(i => ({ item: i, action: "", heading: i.section }))
        const keys = !words && section !== keysSection ? [] : actions.ids()
            .filter(id => !words || found(actions.label(id) + keysSection + actions.scene(id)
                                          + actions.inputs(id).map(k => actions.describe(k)).join(" ")))
            .map(id => ({ item: null, action: id, heading: actions.scene(id) }))
        const all = settings.concat(keys)
        return all.map((row, i) => Object.assign({
            first: (words || section === keysSection) && (i === 0 || all[i - 1].heading !== row.heading)
        }, row))
    }

    function open() {
        message = ""
        search.text = ""
        forceActiveFocus()
    }
    function resetKeys(id: string) {
        const taken = actions.reset(id)
        if (taken.length > 0) {
            actions.reset(id, true)
            message = qsTr("「%1」からは外しました。").arg(taken.map(t => actions.label(t)).join("」「"))
        }
    }

    color: Theme.ground
    Keys.onEscapePressed: closed()

    Connections {
        target: view.actions
        function onBindingsChanged() { ++view.revision }
    }

    FileDialog {
        id: exportFile
        title: qsTr("設定を書き出す")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("設定 (*.json)")]
        onAccepted: view.message = view.preferences.exportTo(selectedFile) || qsTr("書き出しました。")
    }
    FileDialog {
        id: importFile
        title: qsTr("設定を読み込む")
        nameFilters: [qsTr("設定 (*.json)")]
        onAccepted: view.message = view.preferences.importFrom(selectedFile) || qsTr("読み込みました。")
    }

    Timer {
        id: meter
        property string text: ""
        interval: 1000
        repeat: true
        running: view.visible
        triggeredOnStart: true
        onTriggered: text = view.usage()
    }

    // 下のクリックやホイールを、後ろの画面へ通さない
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            Layout.leftMargin: 16
            spacing: Theme.gap
            Text {
                text: qsTr("設定")
                color: Theme.ink
                font.pixelSize: Theme.titleSize
            }
            Field {
                id: search
                Layout.fillWidth: true
                Layout.maximumWidth: 360
                placeholderText: qsTr("設定を探す")
                Accessible.name: placeholderText
            }
            Item { Layout.fillWidth: true }
            FlatButton {
                text: qsTr("閉じる")
                glyph: "M7 7l10 10M17 7L7 17"
                onClicked: view.closed()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: view.wide ? 2 : 1
            columnSpacing: 0
            rowSpacing: 0

            Flow {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: view.wide ? 180 : -1
                Layout.fillWidth: !view.wide
                Layout.margins: 8
                enabled: !view.words
                opacity: enabled ? 1 : 0.4
                Repeater {
                    model: view.sections
                    delegate: AbstractButton {
                        id: tab
                        required property string modelData
                        readonly property bool here: modelData === view.section
                        text: modelData
                        width: view.wide ? 164 : label.implicitWidth + 20
                        height: Theme.target
                        focusPolicy: Qt.TabFocus
                        Accessible.role: Accessible.PageTab
                        onClicked: {
                            view.section = modelData
                            view.message = ""
                            list.positionViewAtBeginning()
                        }
                        background: Rectangle {
                            color: tab.here ? Theme.raised : tab.hovered ? Theme.surface : "transparent"
                            border.width: tab.visualFocus ? 2 : 0
                            border.color: Theme.accent
                        }
                        contentItem: Text {
                            id: label
                            leftPadding: 10
                            verticalAlignment: Text.AlignVCenter
                            text: tab.text
                            color: tab.here ? Theme.ink : Theme.sub
                            font.pixelSize: Theme.textSize
                        }
                    }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: view.rows
                ScrollBar.vertical: ScrollBar {}

                delegate: Column {
                    id: row
                    required property var modelData
                    width: Math.min(list.width, 760)

                    Text {
                        visible: row.modelData.first
                        leftPadding: 16
                        topPadding: 18
                        bottomPadding: 6
                        text: row.modelData.heading
                        color: Theme.sub
                        font.pixelSize: Theme.smallSize
                    }
                    Loader {
                        width: parent.width
                        sourceComponent: row.modelData.item ? settingRow : keyRow
                    }
                    Rectangle { width: parent.width; height: 1; color: Theme.line }

                    Component {
                        id: settingRow
                        GridLayout {
                            id: setting
                            readonly property var item: row.modelData.item
                            readonly property var value: view.preferences.values[item.key]
                            readonly property bool roomy: row.width >= 520
                            columns: roomy ? 3 : 2
                            columnSpacing: Theme.gap
                            rowSpacing: 0

                            Column {
                                Layout.fillWidth: true
                                Layout.columnSpan: setting.roomy ? 1 : 2
                                Layout.leftMargin: 16
                                Layout.rightMargin: setting.roomy ? 0 : 16
                                Layout.topMargin: 10
                                Layout.bottomMargin: setting.roomy ? 10 : 2
                                spacing: 2
                                Text {
                                    width: parent.width
                                    text: setting.item.label
                                    color: Theme.ink
                                    font.pixelSize: Theme.textSize
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    width: parent.width
                                    visible: text
                                    text: setting.item.key === "image.memory" ? meter.text : setting.item.help
                                    color: Theme.sub
                                    font.pixelSize: Theme.smallSize
                                    wrapMode: Text.Wrap
                                }
                            }
                            FlatButton {
                                // 広い時は場所をいつも取っておき、変えた時に横の欄が動かないようにする
                                visible: setting.roomy || enabled
                                Layout.leftMargin: setting.roomy ? 0 : 6
                                opacity: enabled ? 1 : 0
                                enabled: setting.value !== undefined && view.preferences.isDefault(setting.item.key) === false
                                text: qsTr("戻す")
                                Accessible.name: qsTr("%1 を最初の値に戻す").arg(setting.item.label)
                                onClicked: view.preferences.reset(setting.item.key)
                            }
                            Item {
                                Layout.preferredWidth: 230
                                Layout.leftMargin: setting.roomy ? 0 : 16
                                Layout.rightMargin: 16
                                Layout.fillWidth: !setting.roomy
                                implicitHeight: Theme.target + 8
                                Choice {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    visible: setting.item.options.length > 0
                                    options: setting.item.options
                                    current: setting.value
                                    Accessible.name: setting.item.label
                                    onPicked: value => view.preferences.set(setting.item.key, value)
                                }
                                CheckRow {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    visible: setting.item.options.length === 0
                                    text: checked ? qsTr("入") : qsTr("切")
                                    Accessible.name: setting.item.label
                                    checked: setting.value === true
                                    onClicked: {
                                        view.preferences.set(setting.item.key, checked)
                                        checked = Qt.binding(() => setting.value === true)
                                    }
                                }
                            }
                        }
                    }

                    Component {
                        id: keyRow
                        GridLayout {
                            id: keys
                            readonly property string action: row.modelData.action
                            readonly property var inputs: view.revision >= 0 ? view.actions.inputs(action) : []
                            readonly property bool roomy: row.width >= 520
                            columns: roomy ? 2 : 1
                            columnSpacing: Theme.gap
                            rowSpacing: 0

                            Text {
                                Layout.preferredWidth: keys.roomy ? 220 : -1
                                Layout.fillWidth: !keys.roomy
                                Layout.leftMargin: 16
                                Layout.topMargin: keys.roomy ? 0 : 10
                                text: view.actions.label(keys.action)
                                color: Theme.ink
                                font.pixelSize: Theme.textSize
                                wrapMode: Text.Wrap
                            }
                            Flow {
                                Layout.fillWidth: true
                                Layout.leftMargin: keys.roomy ? 0 : 16
                                Layout.rightMargin: 16
                                Layout.topMargin: 4
                                Layout.bottomMargin: 4
                                spacing: 6
                                Repeater {
                                    model: keys.inputs
                                    delegate: FlatButton {
                                        id: key
                                        required property string modelData
                                        readonly property var hidden: view.revision >= 0
                                            ? view.actions.hiddenBy(keys.action, modelData) : []
                                        text: view.actions.describe(modelData) + "　×"
                                        Accessible.name: qsTr("%1 を外す").arg(view.actions.describe(modelData))
                                        ToolTip.visible: hovered
                                        ToolTip.delay: 600
                                        ToolTip.text: hidden.length === 0 ? qsTr("押すと外れます")
                                            : qsTr("押すと外れます。%1では、別の操作になります")
                                                  .arg(hidden.map(h => view.actions.scene(h))
                                                             .filter((s, i, a) => a.indexOf(s) === i).join(qsTr("・")))
                                        onClicked: view.actions.unbind(keys.action, modelData)
                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.topMargin: 4
                                            anchors.bottomMargin: 4
                                            color: "transparent"
                                            border.width: 1
                                            border.color: Theme.line
                                        }
                                    }
                                }
                                FlatButton {
                                    text: keys.inputs.length === 0 ? qsTr("割り当てる") : qsTr("足す")
                                    Accessible.name: qsTr("%1 に割り当てる").arg(view.actions.label(keys.action))
                                    onClicked: capture.begin(keys.action)
                                }
                                FlatButton {
                                    visible: view.revision >= 0 && !view.actions.isDefault(keys.action)
                                    text: qsTr("戻す")
                                    Accessible.name: qsTr("%1 を最初の割り当てに戻す").arg(view.actions.label(keys.action))
                                    onClicked: view.resetKeys(keys.action)
                                }
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    text: qsTr("見つかりません")
                    color: Theme.sub
                    font.pixelSize: Theme.textSize
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        Flow {
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 4
            FlatButton { text: qsTr("書き出す"); onClicked: exportFile.open() }
            FlatButton { text: qsTr("読み込む"); onClicked: importFile.open() }
            FlatButton {
                id: resetAll
                property bool asked: false
                text: asked ? qsTr("設定も割り当ても戻します。もう一度押すと実行") : qsTr("全部を最初に戻す")
                framed: asked
                onClicked: {
                    if (asked) {
                        view.preferences.resetAll()
                        view.actions.resetToDefaults()
                        view.message = qsTr("全部を最初に戻しました。")
                    }
                    asked = !asked
                }
                onActiveFocusChanged: if (!activeFocus) asked = false
                Timer {
                    interval: 5000
                    running: resetAll.asked
                    onTriggered: resetAll.asked = false
                }
            }
            Text {
                height: Theme.target
                leftPadding: 10
                verticalAlignment: Text.AlignVCenter
                text: view.message
                textFormat: Text.PlainText
                color: Theme.sub
                font.pixelSize: Theme.textSize
            }
        }
    }

    KeyCapture {
        id: capture
        anchors.fill: parent
        actions: view.actions
        onFinished: (action, input) => {
            view.forceActiveFocus()
            const hidden = input ? view.actions.hiddenBy(action, input) : []
            view.message = hidden.length === 0 ? ""
                : qsTr("%1では、「%2」が先に効きます。").arg(view.actions.scene(hidden[0]))
                      .arg(view.actions.label(hidden[0]))
        }
    }
}
