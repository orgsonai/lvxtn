import QtQuick
import Lvxtn
import Lvxtn.Core

// 見ている動画や画像 1 つへの操作。元の窓と、切り離した窓の両方で使う
Item {
    id: acts

    property MpvPlayer movie: null
    property MpvPlayer player: movie // 帯に出ているもの。音楽のこともある
    property ImageState look: null
    property ColorState tint: null
    property AnimatedPicture animation: null
    property VideoView view: null
    required property var prefs
    required property var spot // 拡大の中心を返す関数

    signal said(string text, int time) // 変えた値を少しの間だけ出す
    signal pauseAsked
    signal moved // 再生位置を動かした

    function say(text: string, time = 1500) { said(text, time) }

    // 知らない操作なら偽
    function run(action: string): bool {
        switch (action) {
        case "image.animate":
            if (animation)
                animation.playing = !animation.playing
            break
        case "color.brightness.down": stepColor("brightness", qsTr("明るさ"), -5); break
        case "color.brightness.up": stepColor("brightness", qsTr("明るさ"), 5); break
        case "color.contrast.down": stepColor("contrast", qsTr("コントラスト"), -5); break
        case "color.contrast.up": stepColor("contrast", qsTr("コントラスト"), 5); break
        case "color.gamma.down": stepColor("gamma", qsTr("ガンマ"), -5); break
        case "color.gamma.up": stepColor("gamma", qsTr("ガンマ"), 5); break
        case "color.saturation.down": stepColor("saturation", qsTr("鮮やかさ"), -5); break
        case "color.saturation.up": stepColor("saturation", qsTr("鮮やかさ"), 5); break
        case "color.temperature.down": stepColor("temperature", qsTr("暖かさ"), -5); break
        case "color.temperature.up": stepColor("temperature", qsTr("暖かさ"), 5); break
        case "color.hue.down": stepColor("hue", qsTr("色合い"), -5); break
        case "color.hue.up": stepColor("hue", qsTr("色合い"), 5); break
        case "color.shadows.down": stepColor("shadows", qsTr("影"), -5); break
        case "color.shadows.up": stepColor("shadows", qsTr("影"), 5); break
        case "color.highlights.down": stepColor("highlights", qsTr("明るい所"), -5); break
        case "color.highlights.up": stepColor("highlights", qsTr("明るい所"), 5); break
        case "color.blacks.down": stepColor("blacks", qsTr("黒の締まり"), -5); break
        case "color.blacks.up": stepColor("blacks", qsTr("黒の締まり"), 5); break
        case "color.vibrance.down": stepColor("vibrance", qsTr("自然な鮮やかさ"), -5); break
        case "color.vibrance.up": stepColor("vibrance", qsTr("自然な鮮やかさ"), 5); break
        case "color.cast.down": stepColor("cast", qsTr("色かぶり"), -5); break
        case "color.cast.up": stepColor("cast", qsTr("色かぶり"), 5); break
        case "image.nextFrame": animation?.step(1); break
        case "image.previousFrame": animation?.step(-1); break
        case "video.jumpBack": jump("video.jump", -1); break
        case "video.jumpForward": jump("video.jump", 1); break
        case "video.fineBack": jump("video.fine", -1); break
        case "video.fineForward": jump("video.fine", 1); break
        case "video.zoomIn":
        case "image.zoomIn": look?.zoomBy(1.25, spot()); break
        case "video.zoomOut":
        case "image.zoomOut": look?.zoomBy(0.8, spot()); break
        case "video.fit":
        case "image.fit": look?.fit(); break
        case "video.actual":
        case "image.actual": look?.actual(spot()); break
        case "video.rotateRight":
        case "image.rotateRight": look?.rotate(90); break
        case "video.rotateLeft":
        case "image.rotateLeft": look?.rotate(-90); break
        case "video.flipH":
        case "image.flipH": look?.flip(true); break
        case "video.flipV":
        case "image.flipV": look?.flip(false); break
        case "video.centre":
        case "image.centre": look?.recentre(); break
        case "video.reset":
        case "image.reset": resetAll(); break
        case "video.pan":
        case "image.pan": break // 動かした分は drag() で渡す
        case "video.back": jump("video.step", -1); break
        case "video.forward": jump("video.step", 1); break
        case "video.nextSubtitle": stepTrack("subtitle"); break
        case "video.nextAudio": stepTrack("audio"); break
        case "video.subtitleEarlier": stepDelay(-0.1); break
        case "video.subtitleLater": stepDelay(0.1); break
        case "video.aspect": stepAspect(); break
        case "video.slower": stepSpeed(-1); break
        case "video.faster": stepSpeed(1); break
        case "video.normalSpeed":
            if (movie) {
                movie.speed = 1
                say(qsTr("速さ 1 倍"))
            }
            break
        case "video.nextFrame": stepFrame(1); break
        case "video.previousFrame": stepFrame(-1); break
        case "video.restart":
            movie?.seekTo(0)
            say(qsTr("最初から"))
            break
        case "video.nextSection": stepSection(1); break
        case "video.previousSection": stepSection(-1); break
        case "video.addSection":
            if (movie?.loaded && !movie.disc) {
                const added = movie.addSection()
                say(added < 0 ? qsTr("すぐ近くに、もう区切りがあります")
                                     : qsTr("区切りを足しました: %1").arg(Theme.clock(movie.sections[added].start)))
            }
            break
        case "loop.start":
            if (player?.loaded) {
                player.loopFromHere()
                say(player.loopEnd < 0 ? qsTr("ここから: %1。] を押すと、そこまでを繰り返します").arg(Theme.clock(player.loopStart))
                                       : qsTr("繰り返す: %1 〜 %2").arg(Theme.clock(player.loopStart)).arg(Theme.clock(player.loopEnd)), 3000)
            }
            break
        case "loop.end":
            if (player?.loaded)
                say(player.loopToHere() ? qsTr("繰り返す: %1 〜 %2").arg(Theme.clock(player.loopStart)).arg(Theme.clock(player.loopEnd))
                                        : qsTr("始めに近すぎます。もう少し先で押してください"))
            break
        case "loop.clear":
            player?.stopLoop()
            say(qsTr("繰り返す所を消しました"))
            break
        case "video.loopSection": loopSection(); break
        case "video.loopPoints": loopPoints(); break
        case "video.stopLoop":
            movie?.stopLoop()
            say(qsTr("繰り返しをやめました"))
            break
        default: return false
        }
        return true
    }

    // 見せ方と、この動画だけに効く調整を、開いた時の状態へ戻す。設定に残るもの（音量・輪郭・AI など）は変えない
    function stepColor(key: string, label: string, by: real) {
        if (!tint)
            return
        const next = Math.max(-100, Math.min(100, Math.round(tint[key]) + by))
        tint[key] = next
        say(label + " " + (next > 0 ? "+" : "") + next, Theme.glance)
    }

    function resetAll() {
        look?.reset()
        tint?.reset()
        if (view)
            view.aspect = ""
        if (movie) {
            movie.speed = 1
            movie.setSubtitleDelay(0)
            movie.setAudioDelay(0)
            movie.stopLoop()
        }
        say(qsTr("全部元に戻しました"))
    }

    function stepAspect() {
        if (!view)
            return
        const all = ["", "16:9", "4:3", "2.35:1", "1:1"]
        view.aspect = all[(all.indexOf(view.aspect) + 1) % all.length]
        acts.say(qsTr("縦横比 %1").arg(view.aspect || qsTr("元のまま")))
    }

    function stepTrack(what: string) {
        const list = what === "audio" ? movie?.audioTracks : movie?.subtitles
        if (!list || list.length === 0)
            return
        const now = list.findIndex(t => t.value === (what === "audio" ? movie.audioTrack : movie.subtitle))
        const next = list[(now + 1) % list.length]
        movie.selectTrack(what, next.value)
        acts.say((what === "audio" ? qsTr("音声: %1") : qsTr("字幕: %1")).arg(next.label))
    }

    function stepSection(count: int) {
        if (!movie || !movie.loaded)
            return
        const list = movie.sections
        const index = movie.stepSection(count)
        acts.say(index >= 0 ? (index + 1) + " / " + list.length + "　" + list[index].title
                   : list.length === 0 ? qsTr("この動画には区切りが入っていません")
                   : count > 0 ? qsTr("最後の区切りです") : qsTr("最初の区切りです"))
    }

    function loopSection() {
        if (movie?.loopingSection)
            acts.run("video.stopLoop")
        else if (movie?.loopSection())
            acts.say(qsTr("繰り返す: %1").arg(movie.sections[movie.section].title))
        else if (movie?.loaded)
            acts.say(qsTr("ここには区切りがありません"))
    }

    function loopPoints() {
        if (!movie || !movie.loaded)
            return
        if (movie.loopEnd >= 0)
            acts.run("video.stopLoop")
        else if (!movie.markLoop())
            acts.say(qsTr("始めに近すぎます。もう少し先で押してください"))
        else if (movie.loopEnd < 0)
            acts.say(qsTr("ここから繰り返す: %1。もう一度押すと、終わりを決めます").arg(Theme.clock(movie.loopStart)), 3000)
        else
            acts.say(qsTr("繰り返す: %1 〜 %2").arg(Theme.clock(movie.loopStart)).arg(Theme.clock(movie.loopEnd)))
    }

    function stepDelay(seconds: real) {
        if (!movie)
            return
        const next = Math.round((movie.subtitleDelay + seconds) * 10) / 10
        movie.setSubtitleDelay(next)
        acts.say(qsTr("字幕のずれ %1 秒").arg(next.toFixed(1)))
    }

    function stepSpeed(step: int) {
        if (!movie)
            return
        // 1 倍から数えた目盛りの上を動く。端まで行って戻っても、必ず 1 倍を通る
        const size = parseFloat(prefs["video.speedStep"])
        const at = (movie.speed - 1) / size
        const mark = step > 0 ? Math.floor(at + 0.01) + 1 : Math.ceil(at - 0.01) - 1
        const next = Math.round(Math.max(0.1, Math.min(4, 1 + mark * size)) * 100) / 100
        movie.speed = next
        acts.say(qsTr("速さ %1 倍").arg(next))
    }

    // 続けて回した時は、まだ動いていない今の位置ではなく、前に頼んだ行き先から数える
    property real jumpTarget: 0
    property bool passed: false // 最後を越えた
    Timer { id: jumping; interval: 600 }
    // 量は設定の「5s」（秒）か「0.1%」（全体に対する割合）
    function jump(key: string, way: int) {
        if (!movie || !movie.loaded)
            return
        const amount = prefs[key]
        const share = amount.endsWith("%")
        const number = parseFloat(amount)
        if (movie.duration <= 0) { // 長さの分からないもの。割合では動けない
            if (!share)
                movie.seekBy(way * number)
            return
        }
        const past = jumping.running && passed
        // もう終わらせた。勢いで回した分は、次の動画や繰り返した頭へは持ち込まない。
        // ここで jumping を延ばすと、続けて押している間ずっと進めなくなる
        if (way > 0 && (past || movie.ended))
            return
        const from = jumping.running && !past ? jumpTarget : movie.position
        jumpTarget = Math.max(0, Math.min(movie.duration, from + way * (share ? movie.duration * number / 100 : number)))
        jumping.restart()
        passed = jumpTarget >= movie.duration
        movie.seekTo(jumpTarget)
        // 細かく動く時は、動いたことが分かる桁まで出す
        const digits = !share || number >= 1 ? 0 : number >= 0.1 ? 1 : 2
        const part = !share && number % 1 > 0 ? "." + String(Math.floor(jumpTarget % 1 * 100 + 0.001)).padStart(2, "0") : ""
        acts.say((jumpTarget / movie.duration * 100).toFixed(digits) + "%　" + Theme.clock(jumpTarget) + part + " / " + Theme.clock(movie.duration), Theme.glance)
        moved()
    }

    function stepFrame(step: int) {
        if (!movie)
            return
        if (!movie.paused)
            acts.pauseAsked()
        movie.stepFrame(step)
    }
}
