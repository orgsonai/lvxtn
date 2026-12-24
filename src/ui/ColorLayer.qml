import QtQuick

// 色の調整。画像と動画の、どちらの画面にもこれをかける
ShaderEffect {
    required property var tint // ColorState
    property matrix4x4 adjust: tint.matrix
    property real power: tint.power
    fragmentShader: "qrc:/qt/qml/Lvxtn/src/shaders/color.frag.qsb"
}
