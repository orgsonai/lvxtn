pragma Singleton

import QtQuick

// 色と寸法はここだけに書く。ほかのファイルに直接書かない
QtObject {
    property bool dark: true

    readonly property color ground: dark ? "#0a0a0a" : "#f6f6f4"
    readonly property color surface: dark ? "#111111" : "#ffffff"
    readonly property color raised: dark ? "#1a1a1a" : "#ececea"
    readonly property color line: dark ? "#262626" : "#d9d9d6"
    readonly property color ink: dark ? "#f5f5f5" : "#161616"
    readonly property color sub: dark ? "#9a9a9a" : "#5f5f5f"
    readonly property color danger: dark ? "#ef4444" : "#b91c1c"
    // 使うのは「今鳴っている・映っているもの」と再生位置だけ
    readonly property color accent: dark ? "#22c55e" : "#16803c"

    readonly property int target: 40   // 押す所の大きさ
    readonly property int gap: 12
    readonly property int bar: 56
    readonly property int textSize: 14
    readonly property int smallSize: 13
    readonly property int titleSize: 22
    readonly property int fade: 120

    function clock(seconds: real): string {
        const t = Math.max(0, Math.floor(seconds))
        const h = Math.floor(t / 3600)
        const m = Math.floor(t / 60) % 60
        const s = String(t % 60).padStart(2, "0")
        return h > 0 ? h + ":" + String(m).padStart(2, "0") + ":" + s : m + ":" + s
    }
}
