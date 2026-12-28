import QtQuick
import QtQuick.Layouts
import Lvxtn

// 色のつまみ。色の欄と、画像の編集の欄で同じものを出す
ColumnLayout {
    id: rows

    required property var tint // ColorState
    spacing: 2

    Repeater {
        model: [
            { key: "brightness", label: qsTr("明るさ") },
            { key: "contrast", label: qsTr("コントラスト") },
            { key: "gamma", label: qsTr("ガンマ"), hint: qsTr("白と黒は変えずに、中間の明るさを上げ下げします。") },
            { key: "highlights", label: qsTr("明るい所"), hint: qsTr("左へ動かすと、白く飛びかけた空や照明を抑えます。") },
            { key: "shadows", label: qsTr("影"), hint: qsTr("右へ動かすと、暗い所だけを明るくします。") },
            { key: "blacks", label: qsTr("黒の締まり"), hint: qsTr("右へ動かすと、灰色に浮いた黒をしっかり黒くします。") },
            { key: "saturation", label: qsTr("鮮やかさ") },
            { key: "vibrance", label: qsTr("自然な鮮やかさ"), hint: qsTr("色の薄い所ほど濃くします。肌の色や、もう濃い色は変わりにくくなります。") },
            { key: "temperature", label: qsTr("暖かさ") },
            { key: "cast", label: qsTr("色かぶり"), hint: qsTr("左で緑へ、右で赤紫へ寄せます。写真の緑っぽさは、右へ動かすと取れます。") },
            { key: "hue", label: qsTr("色合い") }
        ]
        delegate: AdjustRow {
            required property var modelData
            Layout.fillWidth: true
            label: modelData.label
            hint: modelData.hint ?? ""
            current: rows.tint ? rows.tint[modelData.key] : 0
            onMoved: value => rows.tint[modelData.key] = value
        }
    }
}
