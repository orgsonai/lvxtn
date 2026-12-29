pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Lvxtn

// 小さめの説明や値
Text {
    color: Theme.sub
    font.pixelSize: Theme.smallSize
    font.features: { "tnum": 1 }
    wrapMode: Text.Wrap
}
