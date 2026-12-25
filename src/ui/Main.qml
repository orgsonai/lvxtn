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
    readonly property bool paneShown: (edges ? paneOut || paneHeld : listShown && barShown) && (wide || !(making || batching))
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
    readonly property bool barShown: edges ? barOut : !overlay || idle.running || barHover.hovered || tabsHover.hovered || paneHover.hovered || libraryHover.hovered
    // 全画面では、マウスが端に来た時だけ、その端のものを出す。離れたらすぐ消す
    readonly property bool edges: overlay && fullscreen
    property bool tabsOut: false
    property bool barOut: false
    property bool paneOut: false
    property bool paneHeld: false // 全画面で、キーやボタンで一覧を出した
    readonly property bool tabsShown: edges ? tabsOut : barShown
    // 浮かせた一覧は、全画面では近い方の端から出す
    readonly property string paneSide: {
        const spot = prefs["list.spot"].split(",").map(Number)
        return prefs["list.place"] !== "float" ? prefs["list.place"]
               : spot.length === 4 && spot[0] + spot[2] / 2 > width / 2 ? "right" : "left"
    }
    onEdgesChanged: {
        paneHeld = false
        lookAtEdges()
    }
    onPaneShownChanged: Qt.callLater(() => {
        // 隠れた欄に文字を打っていた時は、キー操作を画面へ戻す
        if (!paneShown && (activeFocusItem === null || !activeFocusItem.visible) && !settingsShown)
            stage.forceActiveFocus()
    })
    function lookAtEdges() {
        if (!edges) {
            tabsOut = barOut = paneOut = false
            return
        }
        if (Overlay.overlay?.visible)
            return // 右クリックのメニューを選んでいる間は、元の欄を残す
        const at = where.point.position
        const here = where.hovered
        const far = paneSide === "right" ? width - 1 - at.x : at.x // 一覧の側の端からの距離
        tabsOut = here && (at.y < 4 || (tabsOut && at.y < tabs.height))
        barOut = here && (at.y >= stage.height - 4 || (barOut && at.y >= bar.y - 10)) // 再生位置の線は、帯より少し上まである
        paneOut = here && !(tabsOut && at.y < tabs.height) && (far < 4 || (paneOut && far < listPlace.width))
    }
    Connections {
        target: window.Overlay.overlay
        function onVisibleChanged() { window.lookAtEdges() }
    }
    property int visibilityBefore: Window.Windowed
    property MpvPlayer movie: null // 今のタブの動画
    readonly property AnimatedPicture animation: core.kind === "image"
        ? ((views.itemAt(core.current)?.["picture"] as ImageView)?.animation ?? null) : null // qmllint disable missing-property
    property ColorState tint: null // 今のタブの色
    property string side: ""       // 横に出している欄: tracks / color / sections
    property bool comparing: false
    property bool plain: false     // 押している間、AI で描き直す前の絵を見る
    property bool held: false      // キーを押し続けていて、同じ入力がくり返し来ている
    // 帯とメディアキーが操作するもの
    readonly property MpvPlayer barPlayer: core.barIsVideo ? movie : core.hasMusic ? music : null
    readonly property bool sounding: barPlayer !== null && barPlayer.loaded
    property ImageState look: null // 今のタブの画像か動画の見せ方
    property string makingAt: "" // 作り始めた時に画面にあったもの
    readonly property real overlap: prefs["music.crossfade"]
    onOverlapChanged: music.setOverlap(overlap)
    readonly property var sound: ({ gains: core.equalizer.on ? core.equalizer.gains : [], headroom: core.equalizer.headroom })
    onSoundChanged: music.setEqualizer(sound.gains, sound.headroom)
    // モニターの色のファイル。消えたり壊れたりしていれば、使わない
    readonly property string screenProfile: core.goodProfile(prefs["look.screenProfile"]) ? prefs["look.screenProfile"] : ""
    property var outputs: [] // つながっている音の出口
    // 選んだ出口がつながっていない時は、おまかせにする。そのまま頼むと、音が出なくなる
    readonly property string output: outputs.some(o => o.value === prefs["sound.device"]) ? prefs["sound.device"] : "auto"
    onOutputChanged: music.setAudioDevice(output)
    function readOutputs() { outputs = music.audioDevices() }
    // 音をほかと混ぜずに出す時、出口を持てるのは 1 つだけ。鳴っているものに渡し、ほかには手放させる
    readonly property bool exclusive: prefs["sound.exclusive"]
    onExclusiveChanged: {
        for (const player of players())
            player.setExclusive(exclusive)
        passSound()
    }
    function players(): var {
        const all = [music]
        for (let i = 0; i < views.count; ++i) {
            const film = views.itemAt(i)?.["movie"] // qmllint disable missing-property
            if (film)
                all.push(film)
        }
        return all
    }
    function passSound() {
        if (!exclusive)
            return
        const all = players()
        const heard = p => p !== music && p.loaded && !p.paused && !p.ended && p.audioTracks.length > 0
        // 動画を 2 つ並べて鳴らしている時は、今のタブのもの
        const next = core.musicPlaying ? music : movie !== null && heard(movie) ? movie : all.find(heard) ?? null
        for (const player of all) {
            if (player !== next)
                player.holdSound(false) // 先に手放させる
        }
        next?.holdSound(true)
    }
    function tellBusy() { core.message = qsTr("音の出口をほかのアプリが使っているので、鳴らせません。「混ぜずに出す」を切ると鳴ります。") }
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
        case "image.nextOne": core.openNeighbor(1, true, true); break
        case "image.previousOne": core.openNeighbor(-1, true, true); break
        case "image.spread": {
            if (held)
                break
            const kinds = ["single", "spread", "cover"]
            const next = (kinds.indexOf(prefs[action]) + 1) % 3
            core.preferences.set(action, kinds[next])
            flash.show([qsTr("1 枚ずつ"), qsTr("2 枚並べる"), qsTr("2 枚並べる（1 枚目は表紙）")][next])
            break
        }
        case "image.pageWay":
            if (held)
                break
            core.preferences.set(action, prefs[action] === "right" ? "left" : "right")
            flash.show(prefs[action] === "right" ? qsTr("右へめくる") : qsTr("左へめくる（左の矢印キーが次）"))
            break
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
        case "music.toggle": core.toggleMusic(); break
        case "music.next": core.stepMusic(1); break
        case "music.previous": core.stepMusic(-1); break
        case "music.shuffle": core.preferences.set("music.shuffle", !prefs["music.shuffle"]); break
        case "volume.mute":
            muted = !muted
            flash.show(muted ? qsTr("消音") : qsTr("音量 %1").arg(Math.round(volume)), muted ? 1500 : Theme.glance)
            break
        case "volume.up":
        case "video.volumeUp": setVolume(volume + prefs["volume.step"]); break
        case "volume.down":
        case "video.volumeDown": setVolume(volume - prefs["volume.step"]); break
        case "window.fullscreen": setFullscreen(!fullscreen); break
        case "window.leaveFullscreen": setFullscreen(false); break
        case "tab.new": core.newTab(); break
        case "tab.close": core.close(core.current); break
        case "tab.reopen": core.reopen(); break
        case "tab.detach": core.detach(); break
        case "tab.next": core.activateNext(1); break
        case "tab.previous": core.activateNext(-1); break
        case "view.list":
            if (edges) {
                paneHeld = !paneShown
                paneOut = false
                break
            }
            listShown = !listShown
            core.preferences.set("list.shown", listShown)
            break
        case "view.lyrics": toggleLyrics(); break
        case "library.open":
            searchingSongs = true
            listShown = true
            paneHeld = edges
            library.begin()
            break
        case "settings.open": settingsShown = !settingsShown; break
        case "playlist.new": core.newPlaylist(); break
        case "video.enhance":
        case "image.enhance":
            core.preferences.set(action, !prefs[action]) // 操作と設定が同じ名前
            flash.show(prefs[action] ? qsTr("輪郭を整える") : qsTr("そのままの絵"))
            break
        case "video.ai":
            if (held)
                break // 押し続けた時に、入と切をくり返さない
            core.preferences.set("video.ai", !prefs["video.ai"])
            flash.show(!prefs["video.ai"] ? qsTr("AI で描き直さない")
                       : core.aiRests ? qsTr("電池で動いているので、AI は休んでいます（設定で変えられます）")
                       : look && look.percent <= 101 ? qsTr("AI で描き直す（この大きさでは、元の絵で足りています）")
                       : prefs["video.aiKind"] === "film" ? qsTr("AI で描き直す: 実写") : qsTr("AI で描き直す: アニメ"), 2500)
            break
        case "video.aiKind":
            if (held)
                break
            core.preferences.set("video.aiKind", prefs["video.aiKind"] === "film" ? "anime" : "film")
            core.preferences.set("video.ai", true) // 選んだのに変わらない、とならないように
            flash.show(prefs["video.aiKind"] === "film" ? qsTr("AI で描き直す: 実写") : qsTr("AI で描き直す: アニメ"))
            break
        case "image.ai":
        case "image.aiKind": {
            if (held)
                break
            if (!core.enhancer.installed()) {
                core.message = qsTr("この版には、画像の AI が入っていません。")
                break
            }
            if (action === "image.aiKind")
                core.preferences.set(action, prefs[action] === "photo" ? "drawing" : "photo")
            core.preferences.set("image.ai", action === "image.aiKind" || !prefs["image.ai"])
            flash.show(!prefs["image.ai"] ? qsTr("AI で描き直さない")
                       : core.aiRests ? qsTr("電池で動いているので、AI は休んでいます（設定で変えられます）")
                       : look && look.percent <= 101 ? qsTr("AI で描き直す（この大きさでは元の絵で足りています。拡大すると効きます）")
                       : prefs["image.aiKind"] === "photo" ? qsTr("AI で描き直す: 写真") : qsTr("AI で描き直す: イラスト"), 2500)
            break
        }
        case "image.aiCompare":
        case "video.aiCompare": plain = true; break // 離すと戻る
        case "playlist.play": core.playRow(list?.focusRow() ?? -1); break
        case "playlist.selectUp": list?.selectStep(-1); break
        case "playlist.selectDown": list?.selectStep(1); break
        case "playlist.selectAll": list?.selectAll(); break
        case "playlist.moveUp": list?.moveSelected(-1); break
        case "playlist.moveDown": list?.moveSelected(1); break
        case "playlist.remove": list?.removeSelected(); break
        case "playlist.findMissing": views.itemAt(core.current)?.["songs"]?.findMissing(); break // qmllint disable missing-property
        case "video.tracks": side = side === "tracks" ? "" : "tracks"; break
        case "sound.open": side = side === "sound" ? "" : "sound"; break
        case "sound.equalizer":
            core.equalizer.on = !core.equalizer.on
            flash.show(core.equalizer.on ? qsTr("イコライザー: 入") : qsTr("イコライザー: 切"))
            break
        case "color.open": side = side === "color" ? "" : "color"; break
        case "color.compare": comparing = true; break // 離すと戻る
        case "shot.seen": takeShot(false); break
        case "shot.original": takeShot(true); break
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
        default:
            if (!acts.run(action))
                console.warn("まだ無い操作:", action)
        }
    }

    // 今の画像と前後を、AI で描き直しておくように頼む。同じことを何度頼んでもよい
    readonly property string aiWish: [prefs["image.ai"], prefs["image.aiKind"], prefs["image.aiClean"], prefs["image.ahead"],
                                      prefs["image.aheadBy"], prefs["image.memory"], prefs["image.aiKeep"], prefs["image.spread"], prefs["image.pageWay"], core.aiRests,
                                      screen.width - screen.sideWidth, screen.height].join()
    onAiWishChanged: betterTimer.restart()
    function askBetter() {
        const lying = look !== null && look.rotation % 180 !== 0
        const w = (screen.width - screen.sideWidth) * Screen.devicePixelRatio
        const h = screen.height * Screen.devicePixelRatio
        core.enhance(!prefs["image.ai"] || core.aiRests ? Qt.size(0, 0) : lying ? Qt.size(h, w) : Qt.size(w, h))
    }
    Timer {
        id: betterTimer
        interval: 400 // 窓の大きさを変えている間は待つ
        onTriggered: window.askBetter()
    }
    Connections {
        target: core.enhancer
        function onFailed(reason) { core.message = reason }
    }

    // 拡大の中心。マウスが絵の上に無ければ真ん中
    function pointerSpot(): point {
        return pointer.containsMouse ? Qt.point(pointer.mouseX, pointer.mouseY)
                                     : Qt.point(pointer.width / 2, pointer.height / 2)
    }

    ViewActions {
        id: acts
        movie: window.movie
        look: window.look
        animation: window.animation
        view: window.movie ? window.videoView() : null
        prefs: window.prefs
        spot: window.pointerSpot
        onSaid: (text, time) => flash.show(text, time)
        onMoved: placeLine.glance()
        onPauseAsked: {
            if (core.barIsVideo)
                core.toggle() // 止めるのは Session を通す
        }
    }

    function videoView(): VideoView {
        return views.itemAt(core.current)?.["video"] ?? null // qmllint disable missing-property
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
        function onChanged() {
            slides.again()
            if (core.kind === "image" && window.prefs["image.ai"])
                betterTimer.restart() // 回すと、収まる大きさが変わる
        }
    }
    Awake {
        active: window.sliding || (window.movie !== null && window.movie.loaded && core.barIsVideo
                                   && !window.movie.paused && !window.movie.ended)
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

    // original なら元の画のまま。画像と、画面に何も無い時は、見たままだけ
    function takeShot(original: bool, row = core.current) {
        const view = views.itemAt(row)
        const film = view["movie"] // qmllint disable missing-property
        if (view["kind"] === "image") { // qmllint disable missing-property
            snapshot.take(view["picture"], snapshot.newPath(view["path"])) // qmllint disable missing-property
        } else if (film?.loaded) {
            const path = snapshot.newPath(view["path"], film.position) // qmllint disable missing-property
            if (original)
                film.snapshot(path)
            else
                snapshot.take(view["video"].picture, path) // qmllint disable missing-property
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
        let action = keymap.lookup(sceneNow(), input)
        if (prefs["image.pageWay"] === "left")
            action = keymap.turned(action, input)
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
        flash.show(qsTr("音量 %1").arg(Math.round(volume)), Theme.glance)
        placeLine.glance()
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
        if (prefs["sound.device"] !== "auto")
            readOutputs()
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
        if (close.accepted)
            Qt.quit() // 切り離した窓が残っていても終わる
    }
    Component {
        id: apartWindow
        ApartWindow {
            session: core
            actions: keymap
            prefs: window.prefs
            volume: window.volume
            muted: window.muted
            onShared: action => window.run(action)
            onVolumeMoved: value => window.setVolume(value)
            onShotAsked: original => window.takeShot(original, tab.index)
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
        onPlaybackChanged: window.passSound()
        onStageChanged: {
            if (window.editing && core.path !== core.photo.path)
                core.photo.close()
            // 一覧から別のものを開いた。覆ったままだと、開いたものが見えない
            window.batching = false
            if (window.making && core.path !== window.makingAt)
                lyricPane.leave()
            if (core.kind !== "image") {
                core.readAhead() // 読んでおいた分を捨てる
                window.askBetter()
            }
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
        onSoundBusy: window.tellBusy()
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
        // タブと帯を除いた所。全画面で隠れている間は、端まで使う
        readonly property real ceiling: window.edges && !window.tabsOut ? 0 : tabs.height
        readonly property real floor: window.edges && !window.barOut ? height : bar.y
        anchors.fill: parent
        focus: true

        Keys.onReleased: event => {
            if (!event.isAutoRepeat)
                window.comparing = window.plain = false
        }
        Keys.onPressed: event => {
            window.held = event.isAutoRepeat
            event.accepted = window.dispatch(keymap.fromKey(event.key, event.modifiers))
            window.held = false
        }

        // 画面。タブごとに 1 枚あり、今のものだけを見せる
        Item {
            id: screen
            anchors.fill: parent
            anchors.topMargin: window.overlay ? 0 : tabs.height
            anchors.bottomMargin: window.overlay ? 0 : bar.height
            anchors.leftMargin: listPlace.beside && listPlace.now === "left" ? listPlace.dockWidth : 0
            anchors.rightMargin: listPlace.beside && listPlace.now === "right" ? listPlace.dockWidth : 0
            // 横に並べている欄の幅。映像はその分だけ狭くする
            readonly property real sideWidth: panelPlace.beside ? panelPlace.width : songView.beside ? songView.width : 0
            readonly property real leftSide: panelPlace.beside && panelPlace.now === "left" ? panelPlace.width : 0
            readonly property real rightSide: sideWidth - leftSide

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
                    required property string title
                    required property bool apart
                    property ApartWindow outside: null // 切り離している間の窓
                    onApartChanged: {
                        videoLoader.item?.["player"].changeScreen() // qmllint disable missing-property
                        if (apart) {
                            outside = apartWindow.createObject(window, { tab: tab })
                            content.parent = outside.place
                        } else {
                            content.parent = tab
                            outside?.destroy()
                            outside = null
                        }
                    }
                    Component.onDestruction: outside?.destroy()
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
                    // 前の動画で使っていた値
                    property string aspect: ""
                    property real speed: 1
                    readonly property PlaylistView songs: playlistLoader.item as PlaylistView
                    readonly property VideoView video: videoLoader.item as VideoView
                    readonly property Item picture: imageLoader.item
                    readonly property bool here: index === core.current

                    anchors.fill: parent
                    anchors.leftMargin: screen.leftSide
                    anchors.rightMargin: screen.rightSide
                    visible: here
                    Connections {
                        target: tab.movie
                        function onLoadedChanged() { window.passSound() }
                        function onPausedChanged() { window.passSound() }
                        function onEndedChanged() { window.passSound() }
                        function onTracksChanged() { window.passSound() }
                        function onSoundBusy() { window.tellBusy() }
                    }
                    onMovieChanged: {
                        movie?.setExclusive(window.exclusive)
                        window.passSound()
                        if (here)
                            window.findMovie()
                    }

                    // 切り離すと、ここだけが別の窓へ移る
                    Item {
                        id: content
                        anchors.fill: parent
                        Loader {
                            id: videoLoader
                            anchors.fill: parent
                            // スクリーンショットは中の絵から撮るので、モニターに合わせた色は入らない
                            layer.enabled: window.screenProfile !== ""
                            layer.effect: ScreenLayer { profile: window.screenProfile }
                            active: tab.kind === "video"
                            sourceComponent: VideoView {
                                id: film
                                session: core
                                tabId: tab.tabId
                                volume: window.loudness
                                hardware: window.prefs["video.hardware"]
                                subtitleFont: window.prefs["subtitle.font"]
                                keepPitch: window.prefs["video.keepPitch"]
                                enhance: window.prefs["video.enhance"]
                                ai: window.prefs["video.ai"] && !core.aiRests ? window.prefs["video.aiKind"] : ""
                                plain: window.plain
                                onAiLowered: spent => flash.show(spent
                                    ? qsTr("AI が間に合わないので、輪郭を整えるだけにしました")
                                    : qsTr("AI が間に合わないので、軽いものに替えました"), 4000)
                                deband: window.prefs["video.deband"]
                                toneMapping: window.prefs["video.toneMapping"]
                                sound: window.sound
                                audioDevice: window.output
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
                                onAspectChanged: tab.aspect = aspect
                                Connections {
                                    target: film.player
                                    function onSpeedChanged() { tab.speed = film.player.speed }
                                }
                                onStarted: {
                                    tab.nextFile()
                                    // 続ける時は、画像をはさんで部品が作り直されていても同じになるように、タブの値を渡し直す
                                    film.aspect = window.prefs["video.nextAspect"] === "keep" ? tab.aspect : ""
                                    film.player.speed = window.prefs["video.nextSpeed"] === "keep" ? tab.speed : 1
                                    if (window.prefs["video.nextView"] === "keep")
                                        film.showLook()
                                    else
                                        tab.look.reset()
                                    tab.lookedAt = ""
                                }
                            }
                        }
                        Loader {
                            id: imageLoader
                            anchors.fill: parent
                            layer.enabled: window.screenProfile !== ""
                            layer.effect: ScreenLayer { profile: window.screenProfile }
                            active: tab.kind === "image" && (tab.here || tab.apart)
                            sourceComponent: ImageView {
                                source: tab.url
                                page: {
                                    window.prefs["image.spread"]; window.prefs["image.pageWay"] // 設定を変えたら、組み直す
                                    return core.pageOf(tab.path)
                                }
                                look: tab.look
                                shownBefore: tab.lookedAt
                                tint: tab.tint
                                colored: tab.colored
                                enhance: window.prefs["image.enhance"]
                                enhancer: core.enhancer
                                ai: window.prefs["image.ai"] && !core.aiRests
                                closeUps: tab.here
                                plain: window.plain
                                keepLook: window.prefs["image.nextView"] === "keep"
                                onBroken: { if (tab.here) slides.again() }
                                onShowed: source => {
                                    if (String(tab.lookedAt) !== String(source))
                                        tab.nextFile()
                                    tab.lookedAt = source
                                    if (tab.here) {
                                        core.readAhead()
                                        window.askBetter()
                                        slides.again()
                                    } else if (tab.apart) {
                                        betterTimer.restart()
                                    }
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
            }

            // 編集中の画像。上のマウスの受け皿を通して操作する
            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: screen.leftSide
                anchors.rightMargin: screen.rightSide
                anchors.bottomMargin: editor.visible && panelPlace.sheet ? editor.height : 0
                visible: window.editing
                color: Theme.ground
                PhotoCanvas {
                    id: canvas
                    anchors.fill: parent
                    layer.enabled: window.screenProfile !== ""
                    layer.effect: ScreenLayer { profile: window.screenProfile }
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

            InputArea {
                id: pointer
                anchors.fill: parent
                anchors.leftMargin: screen.leftSide
                anchors.rightMargin: screen.rightSide
                visible: core.kind !== "playlist"
                cursorShape: window.editing ? canvasCursor : window.barShown || (window.edges && idle.running) ? Qt.ArrowCursor : Qt.BlankCursor
                property int canvasCursor: Qt.ArrowCursor
                actions: keymap
                scene: window.sceneNow
                onInput: name => window.dispatch(name)
                onDragged: (action, distance) => window.drag(action, distance)
                onPositionChanged: mouse => {
                    idle.restart()
                    if (window.editing && !pressed)
                        canvasCursor = canvas.cursorAt(Qt.point(mouse.x, mouse.y))
                    if (window.discMenu && !drawing)
                        window.movie.discPointer(window.look.source(Qt.point(mouse.x, mouse.y)), false)
                }
                // 編集中の左ボタンは、絵の上の操作に使う
                onPressing: mouse => {
                    stage.forceActiveFocus()
                    drawing = window.editing && mouse.button === Qt.LeftButton && mouse.modifiers === Qt.NoModifier
                }
                onDrawn: (what, at) => {
                    if (what === "press")
                        canvas.press(at)
                    else if (what === "move")
                        canvas.drag(at)
                    else
                        canvas.release()
                }
            }

            Flash {
                id: flash
                z: 1 // 歌詞作りの上にも出す
                x: 16 + screen.leftSide
                room: screen.width - screen.sideWidth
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

        HoverHandler {
            id: where
            onPointChanged: window.lookAtEdges()
            onHoveredChanged: window.lookAtEdges()
        }

        // 一覧を置く所
        Placer {
            id: listPlace
            readonly property bool beside: window.paneShown && window.wide && !window.overlay && docked
            visible: window.paneShown && !window.settingsShown
            place: window.edges ? window.paneSide : window.prefs["list.place"]
            spot: window.prefs["list.spot"]
            room: Qt.rect(0, stage.ceiling, stage.width, stage.floor - stage.ceiling)
            sheet: !window.wide
            sheetSize: Qt.size(room.width, room.height)
            movable: !window.edges
            onPlaced: (place, spot) => {
                core.preferences.set("list.spot", spot)
                core.preferences.set("list.place", place)
            }
        }
        FolderPane {
            id: pane
            anchors.fill: listPlace
            session: core
            // 細い窓では、開いたら画面をふさがないように閉じる
            visible: window.paneShown && !window.searchingSongs
            HoverHandler { id: paneHover }
            onSearchAsked: window.run("library.open")
            onDone: {
                window.paneHeld = false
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
                window.paneOut = window.edges && libraryHover.hovered
                window.paneHeld = false
                stage.forceActiveFocus()
            }
        }

        TabStrip {
            id: tabs
            anchors.left: parent.left
            anchors.right: parent.right
            session: core
            visible: window.tabsShown
            HoverHandler { id: tabsHover }
            onRun: action => window.run(action)
        }

        // 色・字幕・音・編集などの欄を置く所。どれも 1 つずつ出る
        Placer {
            id: panelPlace
            readonly property Item panel: editor.visible ? editor : tracks.visible ? tracks : parts.visible ? parts
                                          : colors.visible ? colors : soundPane.visible ? soundPane : null
            readonly property real ceiling: !window.overlay || (window.edges && window.tabsOut) ? tabs.height : 0
            // 広ければ映像の横に並べる。字幕を見ながら、ずれや大きさを直せるように
            readonly property bool beside: panel !== null && panel !== soundPane && docked
            visible: panel !== null
            place: window.prefs["panel.place"]
            spot: window.prefs["panel.spot"]
            room: Qt.rect(screen.x, ceiling, screen.width, stage.floor - ceiling)
            dockWidth: 380
            grip: Theme.target + 12
            sheet: screen.width < 640
            sheetSize: panel === editor ? Qt.size(room.width, Math.min(editor.implicitHeight, room.height * 0.55)) // 絵が見えるように半分まで
                                        : Qt.size(Math.min(380, room.width), Math.min(panel?.implicitHeight ?? 0, room.height))
            onPlaced: (place, spot) => {
                core.preferences.set("panel.spot", spot)
                core.preferences.set("panel.place", place)
            }
        }
        TracksPanel {
            id: tracks
            anchors.fill: panelPlace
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
            anchors.fill: panelPlace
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
            id: soundPane
            anchors.fill: panelPlace
            visible: window.side === "sound" && !window.editing && !window.settingsShown
            equalizer: core.equalizer
            outputs: window.outputs
            output: window.output
            onVisibleChanged: {
                if (visible)
                    window.readOutputs() // 後からつないだものも出す
            }
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }
        ColorPanel {
            id: colors
            anchors.fill: panelPlace
            visible: window.side === "color" && !window.editing && window.tint !== null && !window.settingsShown
            tint: window.tint
            book: core.colors
            onFailed: reason => core.message = reason
            onProfilePicked: file => core.useScreenProfile(file)
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }

        EditPanel {
            id: editor
            anchors.fill: panelPlace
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
            usage: () => core.pictureMemory()
            onClosed: window.settingsShown = false
        }

        // 起きたことを 1 文で。押すと消える
        Rectangle {
            anchors.left: screen.left
            anchors.right: screen.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: parent.height - stage.floor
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
            anchors.bottom: parent.bottom
            anchors.bottomMargin: parent.height - stage.floor
            height: leaveRow.implicitHeight + 20
            visible: asking && core.converting > 0
            onVisibleChanged: {
                if (!visible && asking)
                    Qt.callLater(cancel) // visible を決めている途中で、その元の asking は変えられない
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

        PlaceLine {
            id: placeLine
            player: window.barPlayer
            hidden: !window.barShown
        }
        ControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            player: window.barPlayer
            isVideo: core.barIsVideo
            peekPath: core.barIsVideo && window.prefs["video.peek"] ? core.path : ""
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
            Behavior on opacity { enabled: !window.edges; NumberAnimation { duration: Theme.fade } }
            HoverHandler { id: barHover }
        }
    }
}
