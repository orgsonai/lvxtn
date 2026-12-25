import QtQuick

// モニターの色のファイルを通す。色の調整の後、画面に出す直前にかける
ShaderEffect {
    id: effect

    required property string profile
    property matrix4x4 adjust // 何も変えない値
    property real power: 1
    property real lutSize: 33
    property var lut: table
    fragmentShader: "qrc:/qt/qml/Lvxtn/src/shaders/lut.frag.qsb"

    Image {
        id: table
        visible: false
        source: "image://screen/" + encodeURIComponent(effect.profile)
    }
}
