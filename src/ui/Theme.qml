pragma Singleton

import QtQuick

// 色と寸法はここだけに書く。ほかのファイルに直接書かない
QtObject {
    property bool dark: true

    readonly property color ground: dark ? "#0a0a0a" : "#f6f6f4"
    readonly property color surface: dark ? "#111111" : "#ffffff"
    readonly property color raised: dark ? "#1a1a1a" : "#ececea"
    readonly property color chosen: dark ? "#404040" : "#d0d0cc" // 一覧で選んでいるもの
    readonly property color line: dark ? "#262626" : "#d9d9d6"
    readonly property color ink: dark ? "#f5f5f5" : "#161616"
    readonly property color sub: dark ? "#9a9a9a" : "#5f5f5f"
    readonly property color danger: dark ? "#ef4444" : "#b91c1c"
    // 使うのは「今鳴っている・映っているもの」と再生位置だけ
    readonly property color accent: dark ? "#22c55e" : "#16803c"

    // 文字と間隔の大きさ（設定）
    property real scale: 1
    readonly property int target: Math.round(40 * scale) // 押す所の大きさ
    readonly property int row: Math.round(44 * scale)    // 一覧の 1 行
    readonly property int listBar: 18 // 一覧の送りの棒と、そのつかむ所の幅
    readonly property int wheelStep: row * 4 // ホイールの 1 目盛りで、一覧を送る量
    readonly property int gap: Math.round(12 * scale)
    readonly property int bar: Math.round(56 * scale)
    readonly property int barSlack: Math.round(84 * scale) // 全画面で、帯からこれだけ上へ外れても隠さない
    readonly property int paneSlack: Math.round(32 * scale) // 全画面で、一覧の端からこれだけ外れても隠さない
    readonly property int paneLinger: 400 // それより離れても、戻って来るのを待つ長さ
    readonly property int textSize: Math.round(14 * scale)
    readonly property int smallSize: Math.round(13 * scale)
    readonly property int titleSize: Math.round(22 * scale)
    readonly property int fade: 120
    readonly property int glance: 700 // 位置や音量を変えた時に、値を出しておく長さ

    property int cut: Text.ElideRight // 入りきらない名前の省き方（設定）

    function clock(seconds: real): string {
        const t = Math.max(0, Math.floor(seconds))
        const h = Math.floor(t / 3600)
        const m = Math.floor(t / 60) % 60
        const s = String(t % 60).padStart(2, "0")
        return h > 0 ? h + ":" + String(m).padStart(2, "0") + ":" + s : m + ":" + s
    }
    // 0.01 秒まで
    function fineClock(seconds: real): string {
        const cent = Math.round(Math.abs(seconds) * 100)
        return (seconds < 0 && cent > 0 ? "-" : "") + Math.floor(cent / 6000) + ":"
             + String(Math.floor(cent % 6000 / 100)).padStart(2, "0") + "." + String(cent % 100).padStart(2, "0")
    }
    // 「1:02.5」「62.5」「-3」。読めなければ NaN
    function parseClock(text: string): real {
        const plain = text.trim().replace(/：/g, ":").replace(/^[−－ー]/, "-")
        const parts = plain.replace(/^-/, "").split(":")
        if (parts.length > 3 || parts.some(p => !/^\d+(\.\d*)?$/.test(p)))
            return NaN
        return (plain.startsWith("-") ? -1 : 1) * parts.reduce((sum, p) => sum * 60 + Number(p), 0)
    }
}
