pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Lvxtn
import Lvxtn.Core

ApplicationWindow {
    id: window

    property var startPaths: []
    property real volume: 100
    property bool muted: false // 起動し直すと戻る。音が出ない理由が分からなくならないように
    readonly property real loudness: muted ? 0 : volume
    property bool listShown: true
    readonly property bool paneShown: listShown && barShown && (wide || !(making || batching))
    property bool batching: false // 画像をまとめて変える画面
    property bool searchingSongs: false // 一覧の場所に、フォルダではなく曲探しを出す
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property bool wide: width >= 640
    readonly property var prefs: core.preferences.values
    property bool settingsShown: false
    // 歌詞は、プレイリストの横と画像の横で別々に覚える。曲だけの時はいつも出す
    readonly property string lyricsKey: core.kind === "playlist" ? "lyrics.besideList"
                                        : core.kind === "image" ? "lyrics.besideImage" : ""
    readonly property bool songAlone: core.hasMusic && core.kind === "audio"
    readonly property bool lyricsShown: core.hasMusic && (songAlone || (lyricsKey !== "" && prefs[lyricsKey]
        && (core.song.lines.length > 0 || (core.kind === "playlist" && String(core.song.cover) !== ""))))
    // 画像と動画を窓いっぱいに出し、一覧と帯は上に重ねる。マウスを止めると中身だけになる
    readonly property bool overlay: !settingsShown && (fullscreen || (prefs["look.place"] === "over"
                                    && core.kind !== "" && core.kind !== "playlist" && core.kind !== "audio"))
    readonly property bool barShown: !overlay || idle.running || barHover.hovered || tabsHover.hovered || paneHover.hovered || libraryHover.hovered
    property int visibilityBefore: Window.Windowed
    property MpvPlayer movie: null // 今のタブの動画
    readonly property AnimatedPicture animation: core.kind === "image"
        ? ((views.itemAt(core.current)?.["picture"] as ImageView)?.animation ?? null) : null // qmllint disable missing-property
    property ColorState tint: null // 今のタブの色
    property string side: ""       // 横に出している欄: tracks / color / sections
    property bool comparing: false
    // 帯とメディアキーが操作するもの
    readonly property MpvPlayer barPlayer: core.barIsVideo ? movie : core.hasMusic ? music : null
    readonly property bool sounding: barPlayer !== null && barPlayer.loaded
    property ImageState look: null // 今のタブの画像か動画の見せ方
    property string makingAt: "" // 作り始めた時に画面にあったもの
    readonly property real overlap: prefs["music.crossfade"]
    onOverlapChanged: music.setOverlap(overlap)
    readonly property var sound: ({ gains: core.equalizer.on ? core.equalizer.gains : [], headroom: core.equalizer.headroom })
    onSoundChanged: music.setEqualizer(sound.gains, sound.headroom)
    readonly property bool making: core.lyricMaker.path !== "" // 歌詞に時刻を付けている
    readonly property bool editing: core.photo.path !== "" // 画像の編集中
    readonly property bool discMenu: movie !== null && movie.discMenu

    width: 1120
    height: 700
    minimumWidth: 360
    minimumHeight: 320
    visible: true
    title: core.title ? core.title + " — LVXTN" : "LVXTN"
    color: Theme.ground
    palette {
        window: Theme.surface
        base: Theme.surface
        windowText: Theme.ink
        text: Theme.ink
        buttonText: Theme.ink
        button: Theme.surface
        light: Theme.raised
        midlight: Theme.raised
        mid: Theme.line
        dark: Theme.sub
        highlight: Theme.raised
        highlightedText: Theme.ink
    }

    // 操作の名前から、することを選ぶ。キーやボタンの名前はここに出てこない
    function run(action: string) {
        const list = core.playlist
        switch (action) {
        case "file.open": fileDialog.open(); break
        case "file.openDisc": core.open("/dev/sr0"); break
        case "file.next": core.openNeighbor(1); break
        case "file.previous": core.openNeighbor(-1); break
        case "lyrics.make":
            makingAt = core.path
            core.makeLyrics()
            break
        case "making.mark":
            if (!music.paused && !music.ended)
                core.lyricMaker.mark(music.exactPosition())
            else
                flash.show(qsTr("曲が止まっています"))
            break
        case "making.finish": core.lyricMaker.finish(music.exactPosition()); break
        case "making.undo":
            if (core.lyricMaker.canUndo) {
                core.lyricMaker.undo()
                music.seekTo(core.lyricMaker.resumeAt())
            }
            break
        case "making.toggle": core.toggleMusic(); break
        case "making.back": music.seekBy(-2); break
        case "making.forward": music.seekBy(2); break
        case "making.up": core.lyricMaker.step(-1); break
        case "making.down": core.lyricMaker.step(1); break
        case "making.earlier": core.lyricMaker.nudge(-0.01); break
        case "making.later": core.lyricMaker.nudge(0.01); break
        case "making.muchEarlier": core.lyricMaker.nudge(-0.1); break
        case "making.muchLater": core.lyricMaker.nudge(0.1); break
        case "making.clear": core.lyricMaker.clearHere(); break
        case "making.save": lyricPane.save(); break
        case "making.close": lyricPane.leave(); break
        case "image.batch":
            batching = true
            photos.begin(core.photo.record(), core.path)
            break
        case "edit.open":
            if (animation)
                core.message = qsTr("動く画像は、最初の 1 枚だけを編集します。")
            slideTab = -1
            if (!wide)
                listShown = false // 細い窓では、一覧が絵を隠す
            core.photo.open(core.path, look?.rotation ?? 0, look?.flipH ?? false, look?.flipV ?? false, tint?.values ?? {})
            break
        case "edit.close": core.photo.close(); break
        case "edit.save": core.photo.save(editor.options); break
        case "edit.undo": core.photo.undo(); break
        case "edit.redo": core.photo.redo(); break
        case "edit.rotateRight": core.photo.turn(1); break
        case "edit.rotateLeft": core.photo.turn(-1); break
        case "edit.flipH": core.photo.flip(true); break
        case "edit.flipV": core.photo.flip(false); break
        case "edit.tiltLeft": core.photo.tilt -= 0.5; break
        case "edit.tiltRight": core.photo.tilt += 0.5; break
        case "edit.crop":
        case "edit.text":
        case "edit.line":
        case "edit.arrow":
        case "edit.blur":
        case "edit.mosaic": core.photo.tool = action.slice(5); break
        case "edit.remove": core.photo.removePicked(); break
        case "edit.compare": comparing = true; break // 離すと戻る
        case "edit.brighter": core.photo.tint.brightness = Math.min(100, core.photo.tint.brightness + 5); break
        case "edit.darker": core.photo.tint.brightness = Math.max(-100, core.photo.tint.brightness - 5); break
        case "edit.zoomIn": canvas.zoomBy(1.25, pointerSpot()); break
        case "edit.zoomOut": canvas.zoomBy(0.8, pointerSpot()); break
        case "edit.fit": canvas.fit(); break
        case "edit.pan": break // 動かした分は drag() で渡す
        case "image.next": core.openNeighbor(1, true); break
        case "image.previous": core.openNeighbor(-1, true); break
        case "play.toggle":
            if (animation && !core.hasMusic)
                animation.playing = !animation.playing
            else
                core.toggle()
            break
        case "video.toggle":
            if (core.barIsVideo)
                core.toggle()
            break
        case "image.slideshow": toggleSlides(); break
        case "image.animate":
            if (animation)
                animation.playing = !animation.playing
            break
        case "image.nextFrame": animation?.step(1); break
        case "image.previousFrame": animation?.step(-1); break
        case "music.toggle": core.toggleMusic(); break
        case "music.next": core.stepMusic(1); break
        case "music.previous": core.stepMusic(-1); break
        case "music.shuffle": core.preferences.set("music.shuffle", !prefs["music.shuffle"]); break
        case "volume.mute":
            muted = !muted
            flash.show(muted ? qsTr("消音") : qsTr("音量 %1").arg(Math.round(volume)))
            break
        case "video.jumpBack": jump(-prefs["video.jump"]); break
        case "video.jumpForward": jump(prefs["video.jump"]); break
        case "volume.up":
        case "video.volumeUp": setVolume(volume + prefs["volume.step"]); break
        case "volume.down":
        case "video.volumeDown": setVolume(volume - prefs["volume.step"]); break
        case "window.fullscreen": setFullscreen(!fullscreen); break
        case "window.leaveFullscreen": setFullscreen(false); break
        case "tab.new": core.newTab(); break
        case "tab.close": core.close(core.current); break
        case "tab.reopen": core.reopen(); break
        case "tab.next": core.activateNext(1); break
        case "tab.previous": core.activateNext(-1); break
        case "view.list":
            listShown = !listShown
            core.preferences.set("list.shown", listShown)
            break
        case "view.lyrics": toggleLyrics(); break
        case "library.open":
            searchingSongs = true
            listShown = true
            library.begin()
            break
        case "settings.open": settingsShown = !settingsShown; break
        case "playlist.new": core.newPlaylist(); break
        case "video.zoomIn":
        case "image.zoomIn": look?.zoomBy(1.25, pointerSpot()); break
        case "video.zoomOut":
        case "image.zoomOut": look?.zoomBy(0.8, pointerSpot()); break
        case "video.fit":
        case "image.fit": look?.fit(); break
        case "video.actual":
        case "image.actual": look?.actual(pointerSpot()); break
        case "video.rotateRight":
        case "image.rotateRight": look?.rotate(90); break
        case "video.rotateLeft":
        case "image.rotateLeft": look?.rotate(-90); break
        case "video.enhance":
        case "image.enhance":
            core.preferences.set(action, !prefs[action]) // 操作と設定が同じ名前
            flash.show(prefs[action] ? qsTr("輪郭を整える") : qsTr("そのままの絵"))
            break
        case "video.flipH":
        case "image.flipH": look?.flip(true); break
        case "video.flipV":
        case "image.flipV": look?.flip(false); break
        case "video.pan":
        case "image.pan": break // 動かした分は drag() で渡す
        case "playlist.play": core.playRow(list?.focusRow() ?? -1); break
        case "playlist.selectUp": list?.selectStep(-1); break
        case "playlist.selectDown": list?.selectStep(1); break
        case "playlist.selectAll": list?.selectAll(); break
        case "playlist.moveUp": list?.moveSelected(-1); break
        case "playlist.moveDown": list?.moveSelected(1); break
        case "playlist.remove": list?.removeSelected(); break
        case "playlist.findMissing": views.itemAt(core.current)?.["songs"]?.findMissing(); break // qmllint disable missing-property
        case "video.back": movie?.seekBy(-prefs["video.step"]); break
        case "video.forward": movie?.seekBy(prefs["video.step"]); break
        case "video.tracks": side = side === "tracks" ? "" : "tracks"; break
        case "sound.open": side = side === "sound" ? "" : "sound"; break
        case "sound.equalizer":
            core.equalizer.on = !core.equalizer.on
            flash.show(core.equalizer.on ? qsTr("イコライザー: 入") : qsTr("イコライザー: 切"))
            break
        case "color.open": side = side === "color" ? "" : "color"; break
        case "color.compare": comparing = true; break // 離すと戻る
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
                flash.show(qsTr("速さ 1 倍"))
            }
            break
        case "video.nextFrame": stepFrame(1); break
        case "video.previousFrame": stepFrame(-1); break
        case "shot.seen": takeShot(false); break
        case "shot.original": takeShot(true); break
        case "video.restart":
            movie?.seekTo(0)
            flash.show(qsTr("最初から"))
            break
        case "video.nextSection": stepSection(1); break
        case "video.previousSection": stepSection(-1); break
        case "video.addSection":
            if (movie?.loaded && !movie.disc) {
                const added = movie.addSection()
                flash.show(added < 0 ? qsTr("すぐ近くに、もう区切りがあります")
                                     : qsTr("区切りを足しました: %1").arg(Theme.clock(movie.sections[added].start)))
            }
            break
        case "video.loopSection": loopSection(); break
        case "video.loopPoints": loopPoints(); break
        case "video.stopLoop":
            movie?.stopLoop()
            flash.show(qsTr("繰り返しをやめました"))
            break
        case "video.sections": side = side === "sections" ? "" : "sections"; break
        case "video.discMenu": movie?.discCommand("menu"); break
        case "disc.up": movie?.discCommand("up"); break
        case "disc.down": movie?.discCommand("down"); break
        case "disc.left": movie?.discCommand("left"); break
        case "disc.right": movie?.discCommand("right"); break
        case "disc.select": movie?.discCommand("select"); break
        case "disc.previous": movie?.discCommand("prev"); break
        case "disc.click":
            movie?.discPointer(look.source(Qt.point(pointer.mouseX, pointer.mouseY)), true)
            break
        default: console.warn("まだ無い操作:", action)
        }
    }

    // 拡大の中心。マウスが絵の上に無ければ真ん中
    function pointerSpot(): point {
        return pointer.containsMouse ? Qt.point(pointer.mouseX, pointer.mouseY)
                                     : Qt.point(pointer.width / 2, pointer.height / 2)
    }

    function videoView(): VideoView {
        return views.itemAt(core.current)?.["video"] ?? null // qmllint disable missing-property
    }

    function stepAspect() {
        const view = videoView()
        if (!view)
            return
        const all = ["", "16:9", "4:3", "2.35:1", "1:1"]
        view.aspect = all[(all.indexOf(view.aspect) + 1) % all.length]
        flash.show(qsTr("縦横比 %1").arg(view.aspect || qsTr("元のまま")))
    }

    function stepTrack(what: string) {
        const list = what === "audio" ? movie?.audioTracks : movie?.subtitles
        if (!list || list.length === 0)
            return
        const now = list.findIndex(t => t.value === (what === "audio" ? movie.audioTrack : movie.subtitle))
        const next = list[(now + 1) % list.length]
        movie.selectTrack(what, next.value)
        flash.show((what === "audio" ? qsTr("音声: %1") : qsTr("字幕: %1")).arg(next.label))
    }

    function stepSection(count: int) {
        if (!movie || !movie.loaded)
            return
        const list = movie.sections
        const index = movie.stepSection(count)
        flash.show(index >= 0 ? (index + 1) + " / " + list.length + "　" + list[index].title
                   : list.length === 0 ? qsTr("この動画には区切りが入っていません")
                   : count > 0 ? qsTr("最後の区切りです") : qsTr("最初の区切りです"))
    }

    // 続けている間は、このタブの番号。タブを替えたり、画像でないものを開いたりすると止まる
    property int slideTab: -1
    readonly property bool sliding: slideTab === core.currentId && core.kind === "image"
    onSlidingChanged: {
        if (sliding)
            slides.restart()
        else
            slideTab = -1
    }
    function toggleSlides() {
        if (sliding) {
            slideTab = -1
            flash.show(qsTr("スライドショーを止めました"))
        } else if (core.kind === "image") {
            core.startSlides()
            slideTab = core.currentId
            flash.show(qsTr("スライドショー: %1 秒ごと").arg(prefs["slideshow.seconds"]))
        }
    }
    Timer {
        id: slides
        interval: window.prefs["slideshow.seconds"] * 1000
        onTriggered: {
            if (window.sliding && !core.stepSlide()) {
                window.slideTab = -1
                flash.show(qsTr("スライドショーが終わりました"))
            }
        }
        // 次は、絵が出てから数える。読むのに時間がかかる絵を飛ばさない。自分でめくったり拡大したりした時も、数え直す
        function again() {
            if (window.sliding)
                restart()
        }
    }
    Connections {
        target: window.look
        function onChanged() { slides.again() }
    }
    Awake {
        active: window.sliding || (window.movie !== null && window.movie.loaded && core.barIsVideo
                                   && !window.movie.paused && !window.movie.ended)
    }

    function loopSection() {
        if (movie?.loopingSection)
            run("video.stopLoop")
        else if (movie?.loopSection())
            flash.show(qsTr("繰り返す: %1").arg(movie.sections[movie.section].title))
        else if (movie?.loaded)
            flash.show(qsTr("ここには区切りがありません"))
    }

    function loopPoints() {
        if (!movie || !movie.loaded)
            return
        if (movie.loopEnd >= 0)
            run("video.stopLoop")
        else if (!movie.markLoop())
            flash.show(qsTr("始めに近すぎます。もう少し先で押してください"))
        else if (movie.loopEnd < 0)
            flash.show(qsTr("ここから繰り返す: %1。もう一度押すと、終わりを決めます").arg(Theme.clock(movie.loopStart)), 3000)
        else
            flash.show(qsTr("繰り返す: %1 〜 %2").arg(Theme.clock(movie.loopStart)).arg(Theme.clock(movie.loopEnd)))
    }

    function stepDelay(seconds: real) {
        if (!movie)
            return
        const next = Math.round((movie.subtitleDelay + seconds) * 10) / 10
        movie.setSubtitleDelay(next)
        flash.show(qsTr("字幕のずれ %1 秒").arg(next.toFixed(1)))
    }

    // 動画を見ている時に字幕を落としたら、開かずに足す
    function dropped(urls) {
        const rest = []
        for (const url of urls) {
            if (!(core.barIsVideo && core.isSubtitle(url) && movie?.addSubtitle(url)))
                rest.push(url)
        }
        if (rest.length > 0)
            core.openUrls(rest)
    }

    function stepSpeed(step: int) {
        if (!movie)
            return
        const all = [0.1, 0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4]
        const now = movie.speed
        const next = step > 0 ? all.find(s => s > now + 0.001) : all.findLast(s => s < now - 0.001)
        if (next === undefined)
            return
        movie.speed = next
        flash.show(qsTr("速さ %1 倍").arg(next))
    }

    // 続けて回した時は、まだ動いていない今の位置ではなく、前に頼んだ行き先から数える
    property real jumpTarget: 0
    Timer { id: jumping; interval: 600 }
    function jump(percent: real) {
        if (!movie || !movie.loaded || movie.duration <= 0)
            return
        const from = jumping.running ? jumpTarget : movie.position
        // 最後まで回しても終わらせず、1 秒手前で止める
        jumpTarget = Math.max(0, Math.min(movie.duration - 1, from + movie.duration * percent / 100))
        jumping.restart()
        movie.seekTo(jumpTarget)
        flash.show(Theme.clock(jumpTarget) + " / " + Theme.clock(movie.duration))
    }

    function stepFrame(step: int) {
        if (!movie)
            return
        if (core.barIsVideo && !movie.paused)
            core.toggle() // 止めるのは Session を通す
        movie.stepFrame(step)
    }

    // original なら元の画のまま。画像と、画面に何も無い時は、見たままだけ
    function takeShot(original: bool) {
        const view = views.itemAt(core.current)
        if (core.kind === "image")
            snapshot.take(view["picture"], snapshot.newPath(core.path)) // qmllint disable missing-property
        else if (movie && movie.loaded) {
            const path = snapshot.newPath(core.path, movie.position)
            if (original)
                movie.snapshot(path)
            else
                snapshot.take(videoView().picture, path)
        }
    }

    function shotDone(path: string, ok: bool) {
        if (ok)
            flash.show(qsTr("保存しました: %1").arg(path))
        else
            core.message = qsTr("スクリーンショットを保存できませんでした。")
    }

    function drag(action: string, distance: point) {
        if (action === "image.pan" || action === "video.pan")
            look?.panBy(distance)
        else if (action === "edit.pan")
            canvas.panBy(distance)
    }

    // ほかのアプリから頼まれた。空なら、窓を前に出すだけ
    function openOutside(paths) {
        if (paths.length > 0)
            core.openUrls(paths.map(p => "file://" + p.split("/").map(encodeURIComponent).join("/")),
                          prefs["open.outside"] === "tab" && core.path !== "")
        if (visibility === Window.Minimized)
            show()
        raise()
        requestActivate()
    }

    function sceneNow(): int {
        if (making)
            return Actions.LyricMaking
        let context = Actions.Common
        if (discMenu)
            context = Actions.DiscMenu
        else if (core.kind === "video" || core.kind === "disc" || core.kind === "other")
            context = Actions.Video
        else if (core.kind === "image")
            context = editing ? Actions.ImageEdit : Actions.Image
        else if (core.kind === "playlist")
            context = Actions.Music
        return context
    }

    function dispatch(input: string): bool {
        if (settingsShown || batching)
            return false
        const action = keymap.lookup(sceneNow(), input)
        if (action)
            run(action)
        return action !== ""
    }

    function toggleLyrics() {
        if (lyricsKey === "")
            return
        const on = !prefs[lyricsKey]
        core.preferences.set(lyricsKey, on)
        if (on && !core.hasMusic)
            core.message = qsTr("曲を鳴らすと、歌詞が出ます。")
        else if (on && !lyricsShown)
            core.message = qsTr("この曲の歌詞は見つかりませんでした。")
    }

    function setVolume(value: real) {
        volume = Math.max(0, Math.min(100, value))
        muted = false
        core.preferences.set("volume", volume)
    }

    function setFullscreen(on: bool) {
        if (on === fullscreen)
            return
        if (on) {
            visibilityBefore = visibility
            idle.restart()
            showFullScreen()
        } else {
            visibility = visibilityBefore
        }
    }

    // 今のタブの動画を探し直す
    function findMovie() {
        const view = views.itemAt(core.current)
        movie = view ? view["movie"] : null // qmllint disable missing-property
        tint = view && (core.kind === "image" || core.barIsVideo || (movie !== null)) ? view["tint"] : null // qmllint disable missing-property
        look = view && core.kind !== "playlist" && core.kind !== "audio" && core.kind !== "" ? view["look"] : null // qmllint disable missing-property
    }

    Component.onCompleted: {
        volume = prefs["volume"]
        listShown = prefs["list.shown"]
        keymap.applyChanges(core.preferences.bindings())
        core.restore(startPaths)
        findMovie()
    }
    onClosing: close => {
        core.save()
        for (let i = 0; i < views.count; ++i)
            views.itemAt(i)?.["video"]?.note() // qmllint disable missing-property
        if (core.converting > 0 && !leave.confirmed) {
            close.accepted = false
            leave.ask()
        }
    }
    onOverlayChanged: idle.restart()
    onSettingsShownChanged: {
        if (settingsShown)
            settings.open()
        else
            stage.forceActiveFocus()
    }

    Actions {
        id: keymap
        onBindingsChanged: core.preferences.setBindings(changes())
    }
    Binding {
        target: Theme
        property: "dark"
        value: window.prefs["look.theme"] === "system" ? Application.styleHints.colorScheme !== Qt.ColorScheme.Light
                                                       : window.prefs["look.theme"] === "dark"
    }
    Binding {
        target: Theme
        property: "scale"
        value: window.prefs["look.scale"]
    }
    Connections {
        target: core.preferences
        function onBindingsImported() { keymap.applyChanges(core.preferences.bindings()) }
    }

    Session {
        id: core
        onStartMusic: (path, gain, start, end) => music.openPart(path, gain, start, end)
        onQueueMusic: (path, gain, start, end) => music.queuePath(path, gain, start, end)
        onResumeMusic: music.play()
        onPauseMusic: music.pause()
        onMusicGainChanged: gain => music.setGain(gain)
        onCurrentChanged: {
            window.settingsShown = false
            window.batching = false
            core.photo.close()
            if (window.making)
                lyricPane.leave()
            window.findMovie()
        }
        onStageChanged: {
            if (window.editing && core.path !== core.photo.path)
                core.photo.close()
            // 一覧から別のものを開いた。覆ったままだと、開いたものが見えない
            window.batching = false
            if (window.making && core.path !== window.makingAt)
                lyricPane.leave()
            if (core.kind !== "image")
                core.readAhead() // 読んでおいた分を捨てる
            window.findMovie()
            if (!window.settingsShown)
                stage.forceActiveFocus()
        }
    }
    MusicPlayer {
        id: music
        onEndedChanged: {
            if (ended)
                core.musicEnded()
        }
        // 次の曲がもう鳴り始めている。それでよいかは Session が決める
        onAdvanced: {
            core.musicEnded()
            if (!core.musicPlaying)
                music.pause()
        }
        onFailed: reason => core.musicFailed(reason)
        // 終わりが近い。次の曲を開くと、前の曲と重なって入れ替わる
        onOverlapDue: {
            if (!core.canOverlap())
                return
            music.overlapNext(true)
            core.musicEnded()
            music.overlapNext(false)
        }
    }
    // メディアキーと、デスクトップの音楽の表示。相手がいなければ何も起きない
    Mpris {
        active: window.sounding
        playing: window.sounding && !window.barPlayer.paused && !window.barPlayer.ended
        title: core.barIsVideo ? core.title : core.musicTitle
        artist: core.barIsVideo ? "" : core.musicArtist
        cover: core.barIsVideo ? "" : core.song.cover
        path: core.barIsVideo ? core.path : core.musicPath
        position: window.sounding ? window.barPlayer.position : 0
        duration: window.sounding ? window.barPlayer.duration : 0
        volume: window.loudness / 100
        canStep: !core.barIsVideo && core.hasMusic
        shuffle: window.prefs["music.shuffle"]
        fullscreen: window.fullscreen
        onRun: action => window.run(action)
        onSeekTo: seconds => window.barPlayer?.seekTo(seconds)
        onVolumeAsked: value => window.setVolume(value * 100)
        onRaise: {
            window.raise()
            window.requestActivate()
        }
        onQuit: window.close()
    }
    Binding {
        target: music
        property: "volume"
        value: window.loudness
    }

    Snapshot {
        id: snapshot
        onDone: (path, ok) => window.shotDone(path, ok)
    }
    Connections {
        target: window.movie
        function onSnapped(path, ok) { window.shotDone(path, ok) }
    }

    Connections {
        target: core.sections
        function onSearched(path, count) {
            if (path === core.path && count === 0 && window.side === "sections")
                flash.show(qsTr("区切りになりそうな所は見つかりませんでした"), 3000)
            else if (path === core.path && count > 0)
                flash.show(qsTr("%1 つの区切りに分けました").arg(count), 3000)
        }
        function onFailed(path, reason) { core.message = reason }
    }

    Connections {
        target: core.photo
        function onFailed(reason) { core.message = reason }
        function onSaved(path, replaced) {
            flash.show(replaced ? qsTr("上書きしました。元の画像は控えてあります") : qsTr("保存しました: %1").arg(path), 3000)
            if (replaced && path === core.path) {
                // 向きも色も画像の側に入ったので、見せ方の方は元に戻す。残すと二重にかかる
                look?.reset()
                tint?.reset()
                views.itemAt(core.current)?.["picture"]?.reload() // qmllint disable missing-property
            }
        }
        function onOpened() {
            if (!window.editing)
                stage.forceActiveFocus()
        }
    }

    Timer {
        id: idle
        interval: window.prefs["look.hideAfter"] * 1000
    }

    FileDialog {
        id: fileDialog
        title: qsTr("ファイルを開く")
        fileMode: FileDialog.OpenFiles
        onAccepted: core.openUrls(selectedFiles)
    }

    Item {
        id: stage
        anchors.fill: parent
        focus: true

        Keys.onReleased: event => {
            if (!event.isAutoRepeat)
                window.comparing = false
        }
        Keys.onPressed: event => event.accepted = window.dispatch(keymap.fromKey(event.key, event.modifiers))

        // 画面。タブごとに 1 枚あり、今のものだけを見せる
        Item {
            id: screen
            anchors.fill: parent
            anchors.topMargin: window.overlay ? 0 : tabs.height
            anchors.bottomMargin: window.overlay ? 0 : bar.height
            anchors.leftMargin: window.paneShown && window.wide && !window.overlay ? pane.width : 0
            // 横に並べている欄の幅。映像はその分だけ狭くする
            readonly property real sideWidth: editor.beside ? editor.width : songView.beside ? songView.width : tracks.beside ? tracks.width
                                              : parts.beside ? parts.width : colors.beside ? colors.width : 0

            Repeater {
                id: views
                model: core
                delegate: Item {
                    id: tab

                    required property int index
                    required property int tabId
                    required property string kind
                    required property url url
                    required property string path
                    required property var playlist
                    readonly property MpvPlayer movie: (videoLoader.item as VideoView)?.player ?? null
                    readonly property ImageState look: ImageState {}
                    readonly property ColorState tint: ColorState {}
                    readonly property bool colored: !tint.plain && !window.comparing && !colors.comparing
                    property string colorPath: "" // tint がどのファイルのものか
                    function nextFile() {
                        const next = window.prefs["color.next"]
                        colorPath = ""
                        if (next === "file")
                            tint.setValues(core.colors.of(path))
                        else if (next === "reset")
                            tint.reset()
                        colorPath = path
                    }
                    Connections {
                        target: core.preferences
                        function onChanged(key) {
                            // 選んだ時に出ているファイルの色から覚え始める
                            if (key === "color.next" && window.prefs[key] === "file" && tab.colorPath)
                                core.colors.keep(tab.colorPath, tab.tint.values)
                        }
                    }
                    Connections {
                        target: tab.tint
                        function onChanged() {
                            if (window.prefs["color.next"] === "file" && tab.colorPath)
                                core.colors.keep(tab.colorPath, tab.tint.values)
                        }
                    }
                    property url lookedAt: ""
                    readonly property PlaylistView songs: playlistLoader.item as PlaylistView
                    readonly property VideoView video: videoLoader.item as VideoView
                    readonly property Item picture: imageLoader.item
                    readonly property bool here: index === core.current

                    anchors.fill: parent
                    anchors.rightMargin: screen.sideWidth
                    visible: here
                    onMovieChanged: {
                        if (here)
                            window.findMovie()
                    }

                    Loader {
                        id: videoLoader
                        anchors.fill: parent
                        active: tab.kind === "video"
                        sourceComponent: VideoView {
                            session: core
                            tabId: tab.tabId
                            volume: window.loudness
                            hardware: window.prefs["video.hardware"]
                            subtitleFont: window.prefs["subtitle.font"]
                            keepPitch: window.prefs["video.keepPitch"]
                            enhance: window.prefs["video.enhance"]
                            sound: window.sound
                            subtitleScale: window.prefs["subtitle.scale"]
                            subtitlePosition: window.prefs["subtitle.position"]
                            look: tab.look
                            tint: tab.tint
                            colored: tab.colored
                            onResumed: seconds => {
                                const keys = keymap.inputs("video.restart")
                                flash.show(qsTr("前に止めた %1 から").arg(Theme.clock(seconds))
                                    + (keys.length > 0 ? qsTr("（%1 で最初から）").arg(keymap.describe(keys[0])) : ""), 4000)
                            }
                            onStarted: {
                                tab.nextFile()
                                tab.look.reset()
                                tab.lookedAt = ""
                            }
                        }
                    }
                    Loader {
                        id: imageLoader
                        anchors.fill: parent
                        active: tab.kind === "image" && tab.here
                        sourceComponent: ImageView {
                            source: tab.url
                            look: tab.look
                            shownBefore: tab.lookedAt
                            tint: tab.tint
                            colored: tab.colored
                            enhance: window.prefs["image.enhance"]
                            onBroken: slides.again()
                            onShowed: source => {
                                if (String(tab.lookedAt) !== String(source))
                                    tab.nextFile()
                                tab.lookedAt = source
                                core.readAhead()
                                slides.again()
                            }
                        }
                    }
                    Loader {
                        id: playlistLoader
                        anchors.fill: parent
                        z: 1 // 曲を選べるよう、下のマウスの受け皿より前に出す
                        active: tab.kind === "playlist" && tab.playlist !== null
                        sourceComponent: PlaylistView {
                            session: core
                            playlist: tab.playlist
                        }
                    }
                }
            }

            // 編集中の画像。上のマウスの受け皿を通して操作する
            Rectangle {
                anchors.fill: parent
                anchors.rightMargin: screen.sideWidth
                anchors.bottomMargin: editor.visible && !editor.beside ? editor.height : 0
                visible: window.editing
                color: Theme.ground
                PhotoCanvas {
                    id: canvas
                    anchors.fill: parent
                    editor: core.photo
                    comparing: window.comparing || editor.comparing
                    ground: Theme.ground
                }
                Text {
                    anchors.centerIn: parent
                    visible: window.editing && !core.photo.ready
                    text: qsTr("画像を読んでいます")
                    color: Theme.sub
                    font.pixelSize: Theme.textSize
                }
            }

            MouseArea {
                id: pointer
                anchors.fill: parent
                anchors.rightMargin: screen.sideWidth
                visible: core.kind !== "playlist"
                acceptedButtons: Qt.AllButtons
                hoverEnabled: true
                cursorShape: window.editing ? canvasCursor : window.barShown ? Qt.ArrowCursor : Qt.BlankCursor
                property int canvasCursor: Qt.ArrowCursor
                property bool drawing: false // 左ボタンは、絵の上の操作に使う
                // 押したまま動かした分を、割り当てた操作へ渡す
                property point from
                property string dragging: ""
                property bool dragged: false
                onPositionChanged: mouse => {
                    idle.restart()
                    if (drawing) {
                        canvas.drag(Qt.point(mouse.x, mouse.y))
                        return
                    }
                    if (window.editing && !pressed)
                        canvasCursor = canvas.cursorAt(Qt.point(mouse.x, mouse.y))
                    if (pressed) {
                        const moved = Qt.point(mouse.x - from.x, mouse.y - from.y)
                        if (!dragged && Math.hypot(moved.x, moved.y) < Application.styleHints.startDragDistance)
                            return
                        dragged = true
                        from = Qt.point(mouse.x, mouse.y)
                        if (dragging)
                            window.drag(dragging, moved)
                    }
                    if (window.discMenu)
                        window.movie.discPointer(window.look.source(Qt.point(mouse.x, mouse.y)), false)
                }
                onPressed: mouse => {
                    stage.forceActiveFocus()
                    from = Qt.point(mouse.x, mouse.y)
                    if (window.editing && mouse.button === Qt.LeftButton && mouse.modifiers === Qt.NoModifier) {
                        drawing = true
                        canvas.press(from)
                        return
                    }
                    dragged = false
                    dragging = keymap.lookup(window.sceneNow(), keymap.fromDrag(mouse.button, mouse.modifiers))
                }
                onReleased: {
                    if (drawing)
                        canvas.release()
                }
                onCanceled: {
                    if (drawing)
                        canvas.release()
                    drawing = false
                }
                // 1 回とダブルクリックに別の操作がある時だけ、少し待って区別する
                onClicked: mouse => {
                    if (drawing) {
                        drawing = false
                        return
                    }
                    if (dragged && dragging)
                        return
                    const once = keymap.fromMouse(mouse.button, mouse.modifiers, false)
                    const twice = keymap.lookup(window.sceneNow(), keymap.fromMouse(mouse.button, mouse.modifiers, true))
                    const first = keymap.lookup(window.sceneNow(), once)
                    if (first && twice && first !== twice) {
                        click.input = once
                        click.restart()
                    } else {
                        window.dispatch(once)
                    }
                }
                onDoubleClicked: mouse => {
                    if (window.editing && mouse.button === Qt.LeftButton)
                        return
                    click.stop()
                    window.dispatch(keymap.fromMouse(mouse.button, mouse.modifiers, true))
                }
                Timer {
                    id: click
                    property string input: ""
                    interval: Application.styleHints.mouseDoubleClickInterval
                    onTriggered: window.dispatch(click.input)
                }
                // タッチパッドや細かく回るホイールは、少しずつ何度も届く。1 目盛り分たまったら 1 回にする
                property real turned: 0
                onWheel: wheel => {
                    const delta = wheel.angleDelta.y
                    if (turned * delta < 0)
                        turned = 0
                    turned += delta
                    while (Math.abs(turned) >= 120) {
                        window.dispatch(keymap.fromWheel(turned, wheel.modifiers))
                        turned -= Math.sign(turned) * 120
                    }
                }
            }

            // 変えた値を少しの間だけ出す
            Rectangle {
                id: flash
                z: 1 // 歌詞作りの上にも出す
                function show(text: string, time = 1500) {
                    said.text = text
                    fading.interval = time
                    fading.restart()
                }
                x: 16
                y: 16
                width: said.width + 24
                height: said.height + 16
                visible: fading.running
                color: Theme.surface
                border.color: Theme.line
                Text {
                    id: said
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, screen.width - screen.sideWidth - 56)
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                    elide: Text.ElideMiddle
                }
                Timer { id: fading; interval: 1500 }
            }

            SongView {
                id: songView
                readonly property bool beside: visible && !large && screen.width >= 640
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: large || screen.width < 640 ? parent.width : Math.round(Math.min(420, parent.width * 0.4))
                visible: window.lyricsShown && !colors.visible && !editor.visible
                large: window.songAlone
                song: core.song
                onMakeAsked: window.run("lyrics.make")
                player: music
                title: core.musicTitle
                Rectangle {
                    width: 1
                    height: parent.height
                    color: Theme.line
                    visible: songView.beside
                }
            }

            DropArea {
                id: drop
                anchors.fill: parent
                enabled: core.kind !== "playlist"
                onDropped: event => {
                    if (event.hasUrls)
                        window.dropped(event.urls)
                }
            }

            LyricMakerView {
                id: lyricPane
                anchors.fill: parent
                visible: window.making
                maker: core.lyricMaker
                player: music
                title: core.musicTitle
                song: core.musicPath
                actions: keymap
                onRun: action => window.run(action)
                onSaid: text => flash.show(text, 3000)
                onFailed: reason => core.message = reason
                onSaved: core.song.reload()
                onDone: stage.forceActiveFocus()
            }

            PhotoBatchView {
                id: photos
                anchors.fill: parent
                visible: window.batching
                session: core
                onClosed: {
                    window.batching = false
                    stage.forceActiveFocus()
                }
            }

            // 画面に出すものが無い時
            Column {
                anchors.centerIn: parent
                width: Math.min(500, parent.width - 48)
                visible: (core.kind === "" || core.kind === "audio") && !window.songAlone && !window.making
                spacing: 20

                Text {
                    width: parent.width
                    text: drop.containsDrag ? qsTr("離すと開きます")
                          : core.kind === "audio" ? core.musicTitle
                          : qsTr("動画・音楽・画像・フォルダを、ここに落とす")
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.titleSize
                    wrapMode: Text.Wrap
                }
                Flow {
                    width: parent.width
                    visible: core.kind === ""
                    spacing: Theme.gap
                    FlatButton {
                        text: qsTr("ファイルを開く")
                        framed: true
                        onClicked: window.run("file.open")
                    }
                    FlatButton {
                        text: qsTr("ディスクを開く")
                        onClicked: window.run("file.openDisc")
                    }
                    FlatButton {
                        text: qsTr("プレイリストを作る")
                        onClicked: window.run("playlist.new")
                    }
                }
            }
        }

        FolderPane {
            id: pane
            anchors.top: tabs.bottom
            anchors.bottom: bar.top
            anchors.left: parent.left
            width: window.wide ? 280 : parent.width
            session: core
            // 細い窓では、開いたら画面をふさがないように閉じる
            visible: window.paneShown && !window.searchingSongs
            HoverHandler { id: paneHover }
            onSearchAsked: window.run("library.open")
            onDone: {
                stage.forceActiveFocus()
                if (!window.wide && core.kind !== "")
                    window.listShown = false
            }
        }

        LibraryPane {
            id: library
            anchors.fill: pane
            session: core
            visible: window.paneShown && window.searchingSongs
            HoverHandler { id: libraryHover }
            onDone: pane.done()
            onClosed: {
                window.searchingSongs = false
                stage.forceActiveFocus()
            }
        }

        TabStrip {
            id: tabs
            anchors.left: parent.left
            anchors.right: parent.right
            session: core
            visible: window.barShown
            HoverHandler { id: tabsHover }
            onRun: action => window.run(action)
        }

        TracksPanel {
            id: tracks
            anchors.right: parent.right
            anchors.bottom: bar.top
            width: Math.min(380, parent.width)
            // 広ければ映像の横に並べる。字幕を見ながら、ずれや大きさを直せるように
            readonly property bool beside: visible && screen.width >= 640
            height: beside ? bar.y - (window.overlay ? 0 : tabs.height) : Math.min(implicitHeight, bar.y - tabs.height)
            visible: window.side === "tracks" && core.barIsVideo && window.movie !== null && !window.settingsShown
            player: window.movie
            view: visible ? window.videoView() : null
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }

        SectionsPanel {
            id: parts
            readonly property bool beside: visible && screen.width >= 640
            anchors.right: parent.right
            anchors.bottom: bar.top
            width: Math.min(380, parent.width)
            height: beside ? bar.y - (window.overlay ? 0 : tabs.height) : Math.min(implicitHeight, bar.y - tabs.height)
            visible: window.side === "sections" && core.barIsVideo && window.movie !== null && !window.settingsShown
            player: window.movie
            view: visible ? window.videoView() : null
            book: core.sections
            onAddAsked: window.run("video.addSection")
            onPicked: index => window.movie.goToSection(index)
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }

        SoundPanel {
            anchors.right: parent.right
            anchors.bottom: bar.top
            width: Math.min(380, parent.width)
            height: screen.width >= 640 ? bar.y - (window.overlay ? 0 : tabs.height) : Math.min(implicitHeight, bar.y - tabs.height)
            visible: window.side === "sound" && !window.editing && !window.settingsShown
            equalizer: core.equalizer
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }
        ColorPanel {
            id: colors
            readonly property bool beside: visible && screen.width >= 640
            anchors.right: parent.right
            anchors.bottom: bar.top
            width: Math.min(380, parent.width)
            height: beside ? bar.y - (window.overlay ? 0 : tabs.height) : Math.min(implicitHeight, bar.y - tabs.height)
            visible: window.side === "color" && !window.editing && window.tint !== null && !window.settingsShown
            tint: window.tint
            book: core.colors
            onFailed: reason => core.message = reason
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }

        EditPanel {
            id: editor
            readonly property bool beside: visible && screen.width >= 640
            anchors.right: parent.right
            anchors.bottom: bar.top
            width: beside ? 380 : parent.width
            height: beside ? bar.y - (window.overlay ? 0 : tabs.height)
                           : Math.min(implicitHeight, (bar.y - tabs.height) * 0.55) // 細い窓では、絵が見えるように半分まで
            visible: window.editing && !window.settingsShown && !window.batching
            photo: core.photo
            onRun: action => window.run(action)
            onDone: stage.forceActiveFocus()
        }

        SettingsView {
            id: settings
            anchors.top: tabs.bottom
            anchors.bottom: bar.top
            anchors.left: parent.left
            anchors.right: parent.right
            visible: window.settingsShown
            preferences: core.preferences
            actions: keymap
            onClosed: window.settingsShown = false
        }

        // 起きたことを 1 文で。押すと消える
        Rectangle {
            anchors.left: screen.left
            anchors.right: screen.right
            anchors.bottom: bar.top
            height: note.implicitHeight + 20
            visible: core.message !== ""
            color: Theme.surface
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Text {
                id: note
                anchors.verticalCenter: parent.verticalCenter
                x: 16
                width: parent.width - 32
                text: core.message
                textFormat: Text.PlainText
                color: Theme.ink
                font.pixelSize: Theme.textSize
                wrapMode: Text.Wrap
            }
            TapHandler { onTapped: core.message = "" }
        }

        // 変換の途中で閉じようとした時の確認。変換が終われば消える
        Rectangle {
            id: leave
            property bool asking: false
            property bool confirmed: false
            function ask() {
                asking = true
                stay.forceActiveFocus()
            }
            function cancel() {
                asking = false
                stage.forceActiveFocus()
            }

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: bar.top
            height: leaveRow.implicitHeight + 20
            visible: asking && core.converting > 0
            onVisibleChanged: {
                if (!visible && asking)
                    cancel()
            }
            color: Theme.surface
            Keys.onEscapePressed: cancel()
            // 下の画面へクリックやホイールを通さない
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onWheel: wheel => wheel.accepted = true
            }
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Flow {
                id: leaveRow
                anchors.verticalCenter: parent.verticalCenter
                x: 16
                width: parent.width - 32
                spacing: Theme.gap
                Text {
                    width: Math.min(implicitWidth, parent.width)
                    height: Math.max(implicitHeight, Theme.target)
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("あと %1 個を変換しています。閉じると、残りは変換されません。").arg(core.converting)
                    textFormat: Text.PlainText
                    color: Theme.ink
                    font.pixelSize: Theme.textSize
                    wrapMode: Text.Wrap
                }
                FlatButton {
                    id: stay
                    text: qsTr("変換を続ける")
                    framed: true
                    onClicked: leave.cancel()
                }
                FlatButton {
                    text: qsTr("変換を止めて閉じる")
                    onClicked: {
                        leave.confirmed = true
                        window.close()
                    }
                }
            }
        }

        ControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            player: window.barPlayer
            isVideo: core.barIsVideo
            title: core.barIsVideo ? core.title : core.musicTitle
            musicTitle: core.hasMusic ? core.musicTitle : ""
            musicPlaying: core.musicPlaying
            volume: window.loudness
            muted: window.muted
            shuffle: window.prefs["music.shuffle"]
            // 編集中は、見せ方のボタンを引っ込める。編集の欄に同じものがある
            look: window.editing ? null : window.look
            animation: window.editing ? null : window.animation
            colorful: window.tint !== null && !window.editing
            sound: window.barPlayer !== null && (core.barIsVideo || core.hasMusic)
            shaped: core.equalizer.on
            colored: window.tint !== null && !window.tint.plain
            fullscreen: window.fullscreen
            viewingImage: core.kind === "image" && !window.editing
            sliding: window.sliding
            enabled: window.barShown
            opacity: window.barShown ? 1 : 0
            onRun: action => window.run(action)
            onVolumeMoved: value => window.setVolume(value)
            Behavior on opacity { NumberAnimation { duration: Theme.fade } }
            HoverHandler { id: barHover }
        }
    }
}
