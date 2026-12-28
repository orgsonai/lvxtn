import QtQuick

// 色の調整。画像と動画の、どちらの画面にもこれをかける
ShaderEffect {
    id: effect

    required property var tint // ColorState
    readonly property bool tabled: tint.lutSize > 0 && table.status === Image.Ready
    property matrix4x4 adjust: tint.matrix
    property real power: tint.power
    property vector4d tones: tint.tones
    property real lutSize: tint.lutSize
    property var lut: table
    fragmentShader: "qrc:/qt/qml/Lvxtn/src/shaders/" + (tabled ? "lut" : "color") + ".frag.qsb"

    Image {
        id: table
        visible: false
        source: effect.tint.lut ? "image://lut/" + encodeURIComponent(effect.tint.lut) : ""
    }
}
