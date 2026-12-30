pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Lvxtn
import Lvxtn.Core

ApplicationWindow {
    id: window

    property var startPaths: []
    property string startTab: "" // 別の窓から出て来たタブ
    property bool carried: false // 別の窓のタブから生まれた。前のタブを戻したり、覚えたりしない
    property real volume: 100
    property bool muted: false // 起動し直すと戻る。音が出ない理由が分からなくならないように
    readonly property real loudness: muted ? 0 : volume
    property bool listShown: true
    readonly property bool paneShown: (edges ? paneOut || paneHeld : listShown && barShown) && (wide || !(making || batching))
    property bool batching: false // まとめて変える画面（画像か曲）
    property var batchSongs: null // 変換する並び。画像の時は null
    onBatchingChanged: {
        if (!batching)
            batchSongs = null
    }
    property bool listing: false        // 一覧の場所に、フォルダではなく今のプレイリストを出す
    property bool searchingSongs: false // 一覧の場所に、フォルダではなく曲探しを出す
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property bool wide: width >= 640
    readonly property var prefs: core.preferences.values
    readonly property bool freshTab: prefs["open.inside"] === "tab" && core.path !== "" // 選んだものを、新しいタブで開く
    property bool settingsShown: false
    // 歌詞は、プレイリストの横・画像の横・音楽のタブで別々に覚える
    readonly property string lyricsKey: core.kind === "playlist" ? "lyrics.besideList"
                                        : core.kind === "image" ? "lyrics.besideImage"
                                        : songAlone ? "lyrics.onEffect" : ""
    readonly property bool effectShown: songAlone && core.effects.now !== ""
    readonly property bool songAlone: core.hasMusic && core.kind === "audio"
    readonly property bool lyricsShown: core.hasMusic && (songAlone || (lyricsKey !== "" && prefs[lyricsKey]
        && (core.song.lines.length > 0 || (core.kind === "playlist" && String(core.song.cover) !== ""))))
    // 画像と動画を窓いっぱいに出し、一覧と帯は上に重ねる。マウスを止めると中身だけになる
    readonly property bool overlay: !settingsShown && (fullscreen || (prefs["look.place"] === "over"
                                    && core.kind !== "" && core.kind !== "playlist" && (core.kind !== "audio" || effectShown)))
    readonly property bool barShown: edges ? barOut : !overlay || idle.running || barHover.hovered || tabsHover.hovered || paneHover.hovered || listPlace.gripped || libraryHover.hovered || queueHover.hovered
    // 全画面では、マウスが端に来た時だけ、その端のものを出す。離れたらすぐ消す（帯と一覧は少し余裕を持たせる）
    readonly property bool edges: overlay && fullscreen
    property bool tabsOut: false
    property bool barOut: false
    property bool paneOut: false
    property bool paneHeld: false // 全画面で、キーやボタンで一覧を出した
    readonly property bool tabsShown: tabs.carried !== 0 || (edges ? tabsOut : barShown)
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
            paneLeaving.stop()
            return
        }
        if (Overlay.overlay?.visible)
            return // 右クリックのメニューを選んでいる間は、元の欄を残す
        const at = where.point.position
        const here = where.hovered
        const far = paneSide === "right" ? width - 1 - at.x : at.x // 一覧の側の端からの距離
        tabsOut = here && (at.y < 4 || (tabsOut && at.y < tabs.height))
        barOut = here && (at.y >= stage.height - 4 || (barOut && at.y >= bar.y - Theme.barSlack)) || bar.held
        const covered = tabsOut && at.y < tabs.height
        if (here && !covered && (far < 4 || (paneOut && (far < listPlace.width + Theme.paneSlack || listPlace.pulling)))) {
            paneLeaving.stop()
            paneOut = true
        } else if (covered) {
            paneLeaving.stop()
            paneOut = false
        } else if (paneOut && !paneLeaving.running) {
            paneLeaving.start()
        }
    }
    // 一覧の端をつかもうとして行き過ぎても、すぐ戻れば消えない
    Timer {
        id: paneLeaving
        interval: Theme.paneLinger
        onTriggered: window.paneOut = false
    }
    Connections {
        target: window.Overlay.overlay
        function onVisibleChanged() { window.lookAtEdges() }
    }
    Connections {
        target: bar
        function onHeldChanged() { window.lookAtEdges() }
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
        if (cutPane.player)
            all.push(cutPane.player)
        if (joinPane.player)
            all.push(joinPane.player)
        for (let i = 0; i < views.count; ++i) {
            const film = views.itemAt(i)?.["movie"] // qmllint disable missing-property
            if (film)
                all.push(film)
        }
        return all
    }
    // 並べた動画の音は、みな出す。出口が 1 つしか無い時（混ぜずに出す）だけ、最後に選んだ動いている動画に渡す
    property int heardId: 0
    property bool rolling: false // 並べた動画のどれかが動いている
    function listen() {
        let now = 0, kept = 0, first = 0, any = false
        for (let i = 0; i < views.count; ++i) {
            const view = views.itemAt(i)
            const film = view?.["shown"] ? view["movie"] : null // qmllint disable missing-property
            if (!film || !film.loaded || film.paused || film.ended)
                continue
            any = true
            if (film.audioTracks.length === 0)
                continue
            const id = view["tabId"] // qmllint disable missing-property
            if (i === core.current)
                now = id
            if (id === heardId)
                kept = id
            first = first || id
        }
        heardId = now || kept || first
        rolling = any
    }
    function passSound() {
        listen()
        if (!exclusive)
            return
        const all = players()
        const heard = p => p !== music && p.loaded && !p.paused && !p.ended && p.audioTracks.length > 0
        // 動画を 2 つ並べて鳴らしている時は、今のタブのもの
        const next = core.musicPlaying ? music : movie !== null && heard(movie) ? movie
                     : all.find(p => heard(p) && p === heardMovie()) ?? all.find(heard) ?? null
        for (const player of all) {
            if (player !== next)
                player.holdSound(false) // 先に手放させる
        }
        next?.holdSound(true)
    }
    function heardMovie(): MpvPlayer {
        for (let i = 0; i < views.count; ++i) {
            if (views.itemAt(i)?.["tabId"] === heardId) // qmllint disable missing-property
                return views.itemAt(i)["movie"] // qmllint disable missing-property
        }
        return null
    }
    function tellBusy() { core.message = qsTr("音の出口をほかのアプリが使っているので、鳴らせません。「ほかのアプリの音と混ぜずに出す」を切ると鳴ります。") }
    readonly property bool timing: core.lyricMaker.path !== ""  // 歌詞に時刻を付けている
    readonly property bool cutting: core.songEditor.path !== "" // 曲を編集している
    readonly property bool joining: core.songJoiner.active      // 並びの曲をつないでいる
    readonly property bool making: timing || cutting || joining // 曲の作業の画面が出ている
    function leaveMaking() {
        if (timing)
            lyricPane.leave()
        if (cutting)
            cutPane.leave()
        if (joining)
            joinPane.leave()
    }
    // 編集している間に、別の曲を鳴らした。その曲の編集に切り替えて、続けて鳴らす
    function followSong() {
        if (!cutting || core.musicPath === core.songEditor.path)
            return
        core.editSong()
        if (core.songEditor.path !== core.musicPath)
            cutPane.leave() // ネットワークの曲など、編集できないもの
        else
            cutPane.eager = true
    }
    // ほかの画面を片付けて、曲の作業の画面を出す
    function clearStage() {
        leaveMaking()
        core.photo.close()
        settingsShown = false
        batching = false
        makingAt = core.path
    }
    function convertList(list: var) {
        clearStage()
        batchSongs = list
        batching = true
    }
    function joinList(list: var) {
        clearStage()
        core.joinSongs(list)
    }
    readonly property bool editing: core.photo.path !== "" // 画像の編集中
    readonly property bool discMenu: movie !== null && movie.discMenu

    width: 1120
    height: 700
    minimumWidth: 360
    minimumHeight: 320
    // 前の大きさと場所にしてから出すので、出すのは WindowPlace
    readonly property string caption: songAlone ? core.musicTitle : core.title
    title: caption ? caption + " — LVXTN" : "LVXTN"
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
        if (action.startsWith("split.")) {
            runSplit(action.slice(6))
            return
        }
        if (action.startsWith("cutting.")) {
            (joining ? joinPane : cutPane).act(action)
            return
        }
        switch (action) {
        case "file.open": fileDialog.open(); break
        case "file.openPlace":
            showList(false)
            pane.askPlace()
            break
        case "file.openDisc": core.open("/dev/sr0", freshTab); break
        case "file.next": core.openNeighbor(1); break
        case "file.previous": core.openNeighbor(-1); break
        case "playlist.convert":
            convertList(list ?? core.shown)
            break
        case "playlist.join": joinList(list ?? core.shown); break
        case "lyrics.make":
            leaveMaking()
            makingAt = core.path
            core.makeLyrics()
            break
        case "song.edit":
            leaveMaking()
            makingAt = core.path
            core.editSong()
            break
        case "making.mark":
            if (core.lyricMaker.stage === 3) {
                lyricPane.markHere()
                break
            }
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
            batchSongs = null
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
        case "song.toggle":
        case "music.toggle": core.toggleMusic(); break
        case "music.show": core.showMusic(); break
        case "effect.open": side = side === "effects" ? "" : "effects"; break
        case "effect.toggle":
            core.effects.on = !core.effects.on
            flash.show(core.effects.on ? qsTr("エフェクト: 入") : qsTr("エフェクト: 切"))
            break
        case "effect.next":
        case "effect.previous":
            core.effects.on = true
            core.effects.step(action === "effect.next" ? 1 : -1)
            flash.show(core.effects.label)
            break
        case "effect.random":
            if (held)
                break
            core.effects.random = !core.effects.random
            flash.show(core.effects.random ? qsTr("エフェクトをランダムに替える") : qsTr("エフェクトをこのまま続ける"))
            break
        case "music.next": core.stepMusic(1); break
        case "music.previous": core.stepMusic(-1); break
        case "play.repeat":
            if (held)
                break
            core.cycleRepeat()
            flash.show(core.repeat === "off" ? qsTr("リピート: 切")
                       : core.repeat === "one" ? qsTr("リピート: この 1 つ") : qsTr("リピート: 全体 — %1").arg(core.rangeName), 2000)
            break
        case "list.switch":
            showList(!(listing && paneShown))
            break
        case "list.search":
            showList(false)
            pane.dig(true)
            break
        case "list.pictures":
            if (held)
                break
            core.preferences.set(action, !prefs[action])
            if (!paneShown || listing || searchingSongs)
                showList(false) // 変わった所が見えるように
            break
        case "music.shuffle":
            if (held)
                break
            core.toggleShuffle()
            flash.show(core.shuffle ? qsTr("シャッフル: 入 — %1").arg(core.rangeName) : qsTr("シャッフル: 切"), 2000)
            break
        case "volume.mute":
            muted = !muted
            flash.show(muted ? qsTr("消音") : qsTr("音量 %1").arg(Math.round(volume)), muted ? 1500 : Theme.glance)
            break
        case "volume.up":
        case "video.volumeUp": setVolume(volume + parseFloat(prefs["volume.step"])); break
        case "volume.down":
        case "video.volumeDown": setVolume(volume - parseFloat(prefs["volume.step"])); break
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
        case "folder.up":
        case "folder.down":
            if (!(action === "folder.up" ? core.showParentFolder() : core.showChildFolder()))
                flash.show(action === "folder.up" ? qsTr("これより上のフォルダはありません") : qsTr("戻る先のフォルダはありません"))
            if (!paneShown || listing || searchingSongs)
                showList(false) // 動いた先が見えるように
            break
        case "view.lyrics": toggleLyrics(); break
        case "library.open":
            searchingSongs = true
            listShown = true
            paneHeld = edges
            library.begin()
            break
        case "settings.open": settingsShown = !settingsShown; break
        case "view.menu": screenMenu.open(); break
        case "playlist.new": core.newPlaylist(); break
        case "playlist.addNow": addNow(); break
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
        case "sound.level":
            core.preferences.set("sound.level", !prefs["sound.level"])
            flash.show(prefs["sound.level"] ? qsTr("音量の差をなくす: %1 dB に揃える").arg(prefs["sound.levelAt"]) : qsTr("音量の差をなくす: 切"), 1500)
            break
        case "sound.levelUp":
        case "sound.levelDown":
            core.preferences.set("sound.levelAt", Math.max(-28, Math.min(-4, prefs["sound.levelAt"] + (action === "sound.levelUp" ? 1 : -1))))
            core.preferences.set("sound.level", true)
            flash.show(qsTr("揃える大きさ %1 dB").arg(prefs["sound.levelAt"]), Theme.glance)
            break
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

    // 今見ている動画か、鳴っている曲を、今のプレイリストの後ろに足す
    function addNow() {
        // 一覧で、開いているもの以外を選んでいれば、選んだものを全部足す
        const chosen = pane.visible ? pane.chosenPaths() : []
        if (chosen.length > 1 || (chosen.length === 1 && chosen[0] !== core.path)) {
            const songs = pane.chosenSongs()
            if (songs.length === 0) {
                flash.show(qsTr("画像はプレイリストに入りません"))
                return
            }
            core.addToList(songs)
            flash.show(songs.length > 1 ? qsTr("今のプレイリストに %1 個足しました").arg(songs.length) : qsTr("今のプレイリストに足しました"))
            return
        }
        const path = core.kind === "video" || core.kind === "other" ? core.path
                   : core.hasMusic ? core.musicPath : ""
        if (path === "") {
            flash.show(core.kind === "image" ? qsTr("画像はプレイリストに入りません") : qsTr("動画か曲を開いている時に足せます"))
            return
        }
        core.addToList([path])
        flash.show(qsTr("今のプレイリストに足しました"))
    }

    function showList(on: bool) {
        listing = on
        searchingSongs = false
        listShown = true
        paneHeld = edges
    }

    function runSplit(what: string) {
        if (editing || making || batching)
            return // 作りかけのものを失わないように
        switch (what) {
        case "right": core.splitNext(false); break
        case "down": core.splitNext(true); break
        case "turn": core.splitTurn(); break
        case "leave": core.splitLeave(); break
        case "end": core.splitEnd(); break
        case "toLeft": core.focusToward(0); break
        case "toRight": core.focusToward(1); break
        case "toUp": core.focusToward(2); break
        case "toDown": core.focusToward(3); break
        }
    }

    // 今の画像と前後を、AI で描き直しておくように頼む。同じことを何度頼んでもよい
    readonly property string aiWish: [prefs["image.ai"], prefs["image.aiKind"], prefs["image.aiClean"], prefs["image.ahead"],
                                      prefs["image.aheadBy"], prefs["image.memory"], prefs["image.aiKeep"], prefs["image.spread"], prefs["image.pageWay"], core.aiRests,
                                      screen.here.width, screen.here.height].join()
    onAiWishChanged: betterTimer.restart()
    function askBetter() {
        const lying = look !== null && look.rotation % 180 !== 0
        const w = screen.here.width * Screen.devicePixelRatio
        const h = screen.here.height * Screen.devicePixelRatio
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

    ScreenMenu {
        id: screenMenu
        actions: keymap
        kind: core.kind
        editing: window.editing
        fullscreen: window.fullscreen
        listShown: window.paneShown
        sliding: window.sliding
        animated: window.animation !== null
        shuffle: core.shuffle
        effectsOn: core.effects.on
        effectsRandom: core.effects.random
        canDetach: core.kind === "video" || core.kind === "disc" || core.kind === "other" || core.kind === "image"
        tool: core.photo.tool
        prefs: window.prefs
        onRun: action => window.run(action)
    }

    ViewActions {
        id: acts
        movie: window.movie
        player: window.barPlayer
        look: window.look
        tint: window.tint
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
                                   && !window.movie.paused && !window.movie.ended) || window.rolling
    }

    // 動画を見ている時に字幕を落としたら、開かずに足す
    function dropped(urls) {
        const rest = []
        for (const url of urls) {
            if (!(core.barIsVideo && core.isSubtitle(url) && movie?.addSubtitle(url)))
                rest.push(url)
        }
        if (rest.length > 0)
            core.openUrls(rest, freshTab && core.split === 0) // 分けた画面では、落とした所に出す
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

    // タブを窓の外や、別の lvxtn の窓へ運ぶ
    function viewOf(id: int): var {
        for (let i = 0; i < views.count; ++i) {
            const view = views.itemAt(i)
            if (view?.["tabId"] === id) // qmllint disable missing-property
                return view
        }
        return null
    }
    function packTab(id: int): string {
        const view = viewOf(id)
        const film = view?.["movie"] // qmllint disable missing-property
        const extra = { color: view?.["tint"].values ?? {} } // qmllint disable missing-property
        if (film?.loaded && !film.disc) {
            extra.position = film.ended ? 0 : film.position
            extra.playing = !film.paused && !film.ended
            extra.speed = film.speed
            extra.aspect = view["aspect"] // qmllint disable missing-property
        } else if (id === core.musicId()) {
            extra.position = music.position
        }
        if (carrier.slip !== "")
            extra.slip = carrier.slip
        return core.pack(id, extra)
    }
    function takeTab(packed: string): bool {
        const id = core.unpack(packed)
        if (id === 0)
            return false
        const view = viewOf(id)
        if (view && ["video", "image"].includes(core.kind)) {
            view["brought"] = JSON.parse(packed) // qmllint disable missing-property
            if (String(view["lookedAt"]) !== "") // 画像が、もう出ている // qmllint disable missing-property
                view["nextFile"]() // qmllint disable missing-property
        }
        return true
    }
    function carryOut(id: int, title: string) {
        if (carrier.late) // 前に出したタブの返事を待っている
            return
        carrier.slip = carrier.issue()
        tabDrop.landed = false
        tabDrop.choice = null
        tabDrop.last = Qt.point(-1, -1)
        carrier.id = id
        const taken = carrier.carry(title, { ground: Theme.surface, ink: Theme.ink, line: Theme.line, size: Theme.textSize })
        carrier.id = 0
        if (taken && !tabDrop.landed) { // 受け取ったのが lvxtn かどうかは、札が消えるかで分かる
            carrier.late = id
            lateWait.left = 30
            lateWait.restart()
            return
        }
        carrier.claim(carrier.slip)
        carrier.slip = ""
        const to = tabDrop.choice
        const here = tabDrop.landed
        tabs.aim = null
        if ((here && !to) || (!here && !taken && tabDrop.cancelled())) // 何も起きない所か、Esc でやめた
            return
        if (to?.target !== undefined) {
            core.splitTabs(id, to.target, to.side)
            core.activateId(id)
            return
        }
        if (to?.row !== undefined) {
            core.activateId(id)
            window.placeTab(to.row)
            return
        }
        openApart(id)
    }
    function openApart(id: int) {
        if (views.count > 1 && carrier.launch(packTab(id)))
            core.letGo(id)
    }
    function handOver(id: int) {
        const last = views.count === 1
        core.letGo(id)
        if (last)
            close() // 最後の 1 つが、別の窓へ移った
    }
    Timer {
        id: lateWait
        property int left: 0
        interval: 40
        onTriggered: {
            const given = !carrier.pending(carrier.slip)
            if (!given && --left > 0) {
                restart()
                return
            }
            const id = carrier.late
            const own = !given && carrier.claim(carrier.slip)
            carrier.late = 0
            carrier.slip = ""
            if (own) // 受け取ったのは、ほかのアプリ。窓の外で離したのと同じ
                window.openApart(id)
            else
                window.handOver(id)
        }
    }
    function placeTab(row: int) { // 今のタブを、列のその場所へ
        if (row >= 0)
            core.moveTab(core.current, row)
        core.gather(core.currentId)
    }
    TabCarrier {
        id: carrier
        property int id: 0 // 引いているタブ。ほかの窓のものなら 0
        property int late: 0 // 離した後で、返事を待っているタブ
        property string slip: "" // 引き換えの札
        onWanted: packed = window.packTab(id || late)
    }

    // ほかのアプリから頼まれた。空なら、窓を前に出すだけ
    function openOutside(paths) {
        if (paths.length > 0)
            core.openUrls(paths.map(p => /^[a-z][a-z0-9+.-]*:\/\//i.test(p) ? p : "file://" + p.split("/").map(encodeURIComponent).join("/")),
                          freshTab)
        if (visibility === Window.Minimized)
            show()
        raise()
        requestActivate()
    }

    function sceneNow(): int {
        if (making)
            return cutting || joining ? Actions.SongEditing : Actions.LyricMaking
        let context = Actions.Common
        if (discMenu)
            context = Actions.DiscMenu
        else if (core.kind === "video" || core.kind === "disc" || core.kind === "other")
            context = Actions.Video
        else if (core.kind === "image")
            context = editing ? Actions.ImageEdit : Actions.Image
        else if (core.kind === "playlist")
            context = Actions.Music
        else if (core.kind === "audio")
            context = Actions.Song
        return context
    }

    // 押したままマウスと組み合わせるキーは、離した時に、組み合わせで使っていなければ、そのキーの操作をする
    property string waitingKey: ""
    function pressKey(event): bool {
        const input = keymap.fromKey(event.key, event.modifiers)
        if (!event.isAutoRepeat && input)
            keymap.hold(event.key)
        if (!keymap.leads(input))
            return false
        waitingKey = input
        return true
    }
    function releaseKey(event) {
        if (!keymap.fromKey(event.key, 0))
            return // Ctrl などだけを離した
        const input = keymap.heldUsed() ? "" : waitingKey
        waitingKey = ""
        keymap.hold(0)
        if (input)
            dispatch(input)
    }
    onActiveChanged: {
        if (!active) { // 離したことが届かなくなる
            waitingKey = ""
            keymap.hold(0)
        }
    }
    function dispatch(input: string): bool {
        if (settingsShown || batching)
            return false
        let action = keymap.lookup(sceneNow(), input)
        if (prefs["image.pageWay"] === "left")
            action = keymap.turned(action, input)
        if (action === "window.fullscreen" && input.endsWith("Double"))
            look?.recentre()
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
        else if (on && core.song.lines.length === 0 && (songAlone || !lyricsShown))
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
        listen()
    }

    Component.onCompleted: {
        volume = prefs["volume"]
        listShown = prefs["list.shown"]
        keymap.applyChanges(core.preferences.bindings())
        if (prefs["sound.device"] !== "auto")
            readOutputs()
        if (carried)
            takeTab(startTab)
        else
            core.restore(startPaths)
        findMovie()
    }
    // そのタブを閉じると止まる、再生中か一時停止中のもの。無ければ null
    function playerAt(row: int): MpvPlayer {
        const film = views.itemAt(row)?.["movie"] ?? null // qmllint disable missing-property
        const player = film ?? (core.holdsMusic(row) ? music : null)
        return player && player.loaded && !player.ended ? player : null
    }
    onClosing: close => {
        core.save()
        for (let i = 0; i < views.count; ++i)
            views.itemAt(i)?.["video"]?.note() // qmllint disable missing-property
        if (core.converting > 0 && !leave.confirmed) {
            close.accepted = false
            leave.ask()
        } else if (prefs["tabs.ask"] && !leave.confirmed && !(closing.confirmed && closing.tabId === 0) && playerAt(core.current)) {
            close.accepted = false
            if (visibility === Window.Minimized)
                showNormal() // 見えない所で聞いても気づけない
            requestActivate()
            closing.askFor(core.current, 0)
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
        property: "cut"
        value: window.prefs["list.cut"] === "middle" ? Text.ElideMiddle : Text.ElideRight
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
        onStartMusic: (path, gain, start, end, from) => music.openPart(path, gain, start, end, from)
        onQueueMusic: (path, gain, start, end) => music.queuePath(path, gain, start, end)
        onResumeMusic: music.play()
        onPauseMusic: music.pause()
        onSongParking: core.parkAt(music.position)
        onMusicGainChanged: gain => music.setGain(gain)
        onCurrentChanged: {
            window.settingsShown = false
            window.batching = false
            closing.asking = false // 聞いていたタブが、もう無いかもしれない
            core.photo.close()
            window.leaveMaking()
            window.findMovie()
        }
        onPlaybackChanged: {
            if (window.cutting && core.musicPath !== core.songEditor.path)
                Qt.callLater(window.followSong)
            else if (window.making && core.musicPlaying) { // 帯のボタンで、元の曲を鳴らした
                cutPane.stop()
                joinPane.stop()
            }
            window.passSound()
        }
        onSplitChanged: window.passSound()
        property string songTab: "" // 音楽のタブで、曲が替わっただけの時を見分ける
        onStageChanged: {
            const same = core.kind === "audio" ? String(core.currentId) : ""
            const onlySong = same !== "" && same === songTab
            songTab = same
            if (onlySong)
                return // 打ちかけの文字や、開いている欄をそのままにする
            if (window.editing && core.path !== core.photo.path)
                core.photo.close()
            // 一覧から別のものを開いた。覆ったままだと、開いたものが見えない
            window.batching = false
            if (window.cutting && core.kind === "audio")
                window.makingAt = core.path // 曲が替わったら followSong
            else if (window.making && core.path !== window.makingAt)
                window.leaveMaking()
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
        readonly property bool leveling: window.prefs["sound.level"]
        onLevelingChanged: setLeveling(leveling)
        readonly property int netAhead: window.prefs["net.ahead"]
        readonly property int netMemory: window.prefs["net.memory"]
        onNetAheadChanged: setAhead(netAhead, netMemory)
        onNetMemoryChanged: setAhead(netAhead, netMemory)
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
        active: sounding
        id: keys
        readonly property MpvPlayer player: core.keysAreVideo ? window.barPlayer : core.hasMusic ? music : window.barPlayer
        readonly property bool sounding: player !== null && player.loaded
        playing: sounding && !player.paused && !player.ended
        title: core.keysAreVideo ? core.title : core.musicTitle
        artist: core.keysAreVideo ? "" : core.musicArtist
        cover: core.keysAreVideo ? "" : core.song.cover
        path: core.keysAreVideo ? core.path : core.musicPath
        position: sounding ? player.position : 0
        duration: sounding ? player.duration : 0
        volume: window.loudness / 100
        canStep: core.canStep || (!core.keysAreVideo && core.hasMusic)
        shuffle: core.shuffle
        fullscreen: window.fullscreen
        onRun: action => {
            // 動画を見終わって音楽が鳴っている間は、音楽の方を動かす
            if (player === music && action === "play.toggle")
                window.run("music.toggle")
            else if (player === music && (action === "music.next" || action === "music.previous"))
                core.stepMusic(action === "music.next" ? 1 : -1, true)
            else
                window.run(action)
        }
        onSeekTo: seconds => player?.seekTo(seconds)
        onVolumeAsked: value => window.setVolume(value * 100)
        onRaise: {
            window.raise()
            window.requestActivate()
        }
        onQuit: window.close()
    }
    Binding { target: core; property: "listSide"; value: window.listing }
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
        onAccepted: core.openUrls(selectedFiles, window.freshTab)
    }

    Item {
        id: stage
        // タブと帯を除いた所。全画面で隠れている間は、端まで使う
        readonly property real ceiling: window.edges && !window.tabsOut ? 0 : tabs.height
        readonly property real floor: window.edges && !window.barOut ? height : bar.y
        anchors.fill: parent
        focus: true

        Keys.onReleased: event => {
            if (event.isAutoRepeat)
                return
            window.comparing = window.plain = false
            window.releaseKey(event)
        }
        Keys.onPressed: event => {
            window.held = event.isAutoRepeat
            event.accepted = window.pressKey(event) || window.dispatch(keymap.fromKey(event.key, event.modifiers))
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
            readonly property real sideWidth: panelPlace.beside ? panelPlace.width : songView.beside ? lyricWidth : 0
            readonly property real lyricWidth: Math.round(Math.min(420, width * 0.4))
            readonly property real leftSide: panelPlace.beside && panelPlace.now === "left" ? panelPlace.width : 0
            readonly property real rightSide: sideWidth - leftSide
            // 分けた所の、画面での場所。area は全体を 1 とした割合
            function spread(area: rect): rect {
                const w = width - sideWidth
                const x = Math.round(area.x * w), y = Math.round(area.y * height)
                return Qt.rect(leftSide + x, y, Math.round((area.x + area.width) * w) - x,
                               Math.round((area.y + area.height) * height) - y)
            }
            // 分けている時は、選んでいる印の枠の分だけ内側にする。映像に重ねない
            function place(area: rect, split: bool): rect {
                const all = spread(area)
                return split ? Qt.rect(all.x + 2, all.y + 2, all.width - 4, all.height - 4) : all
            }
            readonly property rect here: place(core.area, core.split !== 0) // 今のタブの所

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
                    required property int split
                    required property rect area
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
                    property var brought: null // 別の窓から来たタブの、色・速さ・縦横比
                    function nextFile() {
                        if (brought) {
                            tint.setValues(brought.color ?? {})
                            brought = null
                            colorPath = path
                            return
                        }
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

                    readonly property bool shown: here || (split !== 0 && split === core.split)

                    readonly property rect box: screen.place(area, split !== 0)
                    x: box.x
                    y: box.y
                    width: box.width
                    height: box.height
                    visible: shown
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
                                ahead: window.prefs["net.ahead"]
                                aheadMemory: window.prefs["net.memory"]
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
                                leveling: window.prefs["sound.level"]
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
                                    const given = tab.brought
                                    tab.nextFile()
                                    // 続ける時は、画像をはさんで部品が作り直されていても同じになるように、タブの値を渡し直す
                                    film.aspect = given ? given.aspect ?? "" : window.prefs["video.nextAspect"] === "keep" ? tab.aspect : ""
                                    film.player.speed = given ? given.speed ?? 1 : window.prefs["video.nextSpeed"] === "keep" ? tab.speed : 1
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
                            active: tab.kind === "image" && (tab.shown || tab.apart)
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
                                    } else if (tab.apart || tab.shown) {
                                        betterTimer.restart()
                                    }
                                }
                            }
                        }
                        Loader {
                            anchors.fill: parent
                            active: tab.kind === "audio" && tab.shown && core.hasMusic && core.effects.now !== ""
                            layer.enabled: window.screenProfile !== ""
                            layer.effect: ScreenLayer { profile: window.screenProfile }
                            sourceComponent: EffectView {
                                deck: core.effects
                                player: music
                                song: core.musicPath
                                songStart: core.musicStart
                                songEnd: core.musicEnd
                                seconds: window.prefs["effect.seconds"]
                                visible: tab.shown && !window.settingsShown && window.visibility !== Window.Minimized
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
                                onJoinAsked: window.joinList(tab.playlist)
                            }
                        }
                    }

                    // 並べているが、選んでいない画面。押すと選ぶ。ホイールは、指している画面に効く
                    Text {
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 32)
                        visible: !tab.here && (tab.kind === "" || (tab.kind === "audio" && core.effects.now === ""))
                        text: tab.kind === "audio" ? tab.title : qsTr("ここに落とすか、押してから一覧で選びます")
                        textFormat: Text.PlainText
                        color: Theme.sub
                        font.pixelSize: Theme.textSize
                        wrapMode: Text.Wrap
                    }
                    InputArea {
                        anchors.fill: parent
                        z: 2
                        visible: (!tab.here || pressed) && !window.editing && !window.making && !window.batching
                        cursorShape: pointer.cursorShape
                        actions: keymap
                        scene: window.sceneNow
                        onPressing: {
                            core.activate(tab.index)
                            stage.forceActiveFocus()
                        }
                        // 選ぶだけのクリックで、動画を止めたりしない
                        onInput: name => {
                            if (name.includes("MouseLeft"))
                                return
                            core.activate(tab.index)
                            window.dispatch(name)
                        }
                        onDragged: (action, distance) => window.drag(action, distance)
                        onPositionChanged: idle.restart()
                    }
                    DropArea {
                        anchors.fill: parent
                        z: 2
                        enabled: tab.shown && !tab.here
                        onDropped: event => {
                            if (event.hasUrls) {
                                core.activate(tab.index)
                                window.dropped(event.urls)
                            }
                        }
                    }
                }
            }

            // 編集中の画像。上のマウスの受け皿を通して操作する
            Rectangle {
                x: screen.here.x
                y: screen.here.y
                width: screen.here.width
                height: screen.here.height - (editor.visible && panelPlace.sheet ? editor.height : 0)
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
                x: screen.here.x
                y: screen.here.y
                width: screen.here.width
                height: screen.here.height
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

            // 選んでいる画面の印と、境目
            Rectangle {
                visible: core.split !== 0 && (window.barShown || (window.edges && idle.running)) // 全画面では、マウスを動かしている間
                x: screen.here.x - 2
                y: screen.here.y - 2
                width: screen.here.width + 4
                height: screen.here.height + 4
                color: "transparent"
                // 全画面では、明るい絵の上でも分かるように、少し太く白くする
                border.width: window.edges ? 3 : 2
                border.color: window.edges ? Theme.ink : Theme.sub
            }
            Repeater {
                model: core.splitLines.length
                delegate: MouseArea {
                    id: line
                    required property int index
                    readonly property var split: core.splitLines[index] ?? ({ area: Qt.rect(0, 0, 1, 1), down: false, part: 0.5 })
                    readonly property rect all: screen.spread(split.area)
                    x: split.down ? all.x : all.x + all.width * split.part - 4
                    y: split.down ? all.y + all.height * split.part - 4 : all.y
                    width: split.down ? all.width : 8
                    height: split.down ? 8 : all.height
                    enabled: !window.editing
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: split.down ? Qt.SplitVCursor : Qt.SplitHCursor
                    onPositionChanged: mouse => {
                        idle.restart()
                        if (!pressed)
                            return
                        const at = mapToItem(screen, mouse.x, mouse.y)
                        core.setSplitPart(index, split.down ? (at.y - all.y) / all.height : (at.x - all.x) / all.width)
                    }
                    onDoubleClicked: core.setSplitPart(index, 0.5)
                    Rectangle {
                        anchors.centerIn: parent
                        width: line.split.down ? parent.width : 2
                        height: line.split.down ? 2 : parent.height
                        visible: line.containsMouse || line.pressed
                        color: Theme.ink
                    }
                }
            }

            // タブを引いて来た時の、離すと入る所
            Rectangle {
                id: landing
                visible: tabs.aim !== null
                readonly property rect box: tabs.aim?.box ?? Qt.rect(0, 0, 0, 0)
                x: box.x
                y: box.y
                width: box.width
                height: box.height
                color: tabs.aim?.target === undefined ? "transparent" : Qt.alpha(Theme.ink, 0.2)
                border.width: 2
                border.color: Theme.ink
                Rectangle {
                    anchors.centerIn: parent
                    width: landingText.implicitWidth + 24
                    height: landingText.implicitHeight + 16
                    color: Theme.surface
                    border.color: Theme.line
                    Text {
                        id: landingText
                        anchors.centerIn: parent
                        text: tabs.aim?.text ?? ""
                        color: Theme.ink
                        font.pixelSize: Theme.textSize
                    }
                }
            }

            Flash {
                id: flash
                z: 1 // 歌詞作りの上にも出す
                x: 16 + screen.here.x
                y: 16 + screen.here.y
                room: screen.here.width
            }

            SongView {
                id: songView
                readonly property bool beside: visible && !large && screen.width >= 640
                x: large ? screen.here.x : screen.width - width
                y: large ? screen.here.y : 0
                width: large ? screen.here.width : screen.width < 640 ? parent.width : screen.lyricWidth
                height: large ? screen.here.height : parent.height
                visible: (window.lyricsShown && !colors.visible && !editor.visible) || window.effectShown
                large: window.songAlone
                over: window.effectShown
                words: !window.songAlone || window.prefs["lyrics.onEffect"]
                early: window.prefs["lyrics.early"]
                onInput: name => window.dispatch(name)
                awake: idle.running
                covered: {
                    const under = screen.x + x + width - panelPlace.x
                    return effectPane.visible && under > 0 && under < width * 0.7 ? under : 0
                }
                artist: core.musicArtist
                song: core.song
                onMakeAsked: window.run("lyrics.make")
                onEditAsked: window.run("song.edit")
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
                x: screen.here.x
                y: screen.here.y
                width: screen.here.width
                height: screen.here.height
                enabled: core.kind !== "playlist"
                onDropped: event => {
                    if (event.hasUrls)
                        window.dropped(event.urls)
                }
            }

            LyricMakerView {
                id: lyricPane
                anchors.fill: parent
                visible: window.timing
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

            SongEditView {
                id: cutPane
                anchors.fill: parent
                visible: window.cutting
                editor: core.songEditor
                actions: keymap
                title: core.musicTitle
                volume: window.muted ? 0 : window.loudness
                output: window.output
                exclusive: window.exclusive
                onRun: action => window.run(action)
                onSaid: text => flash.show(text, 3000)
                onFailed: reason => core.message = reason
                onSounding: {
                    if (player && !player.paused && core.musicPlaying)
                        core.toggleMusic()
                    window.passSound()
                }
                onDone: stage.forceActiveFocus()
            }

            SongJoinView {
                id: joinPane
                anchors.fill: parent
                visible: window.joining
                joiner: core.songJoiner
                actions: keymap
                volume: window.muted ? 0 : window.loudness
                output: window.output
                exclusive: window.exclusive
                onRun: action => window.run(action)
                onSaid: text => flash.show(text, 3000)
                onFailed: reason => core.message = reason
                onSounding: {
                    if (player && !player.paused && core.musicPlaying)
                        core.toggleMusic()
                    window.passSound()
                }
                onDone: stage.forceActiveFocus()
            }

            PhotoBatchView {
                id: photos
                anchors.fill: parent
                visible: window.batching && window.batchSongs === null
                session: core
                onClosed: {
                    window.batching = false
                    stage.forceActiveFocus()
                }
            }

            Loader {
                anchors.fill: parent
                active: window.batching && window.batchSongs !== null
                sourceComponent: SongBatchView {
                    playlist: window.batchSongs
                    name: window.batchSongs === core.list ? qsTr("今のプレイリスト") : window.batchSongs.name
                    onClosed: {
                        window.batching = false
                        stage.forceActiveFocus()
                    }
                }
            }

            // 画面に出すものが無い時
            Column {
                x: screen.here.x + (screen.here.width - width) / 2
                y: screen.here.y + (screen.here.height - height) / 2
                width: Math.min(500, screen.here.width - 48)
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
            stretches: true
            wanted: window.prefs["list.width"]
            onStretched: width => core.preferences.set("list.width", width)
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
            placer: listPlace
            session: core
            // 細い窓では、開いたら画面をふさがないように閉じる
            visible: window.paneShown && !window.searchingSongs && !window.listing
            HoverHandler { id: paneHover }
            onPicked: listing => window.showList(listing)
            onSearchAsked: window.run("library.open")
            onEntered: stage.forceActiveFocus()
            onRun: action => window.run(action)
            onDone: {
                window.paneHeld = false
                stage.forceActiveFocus()
                if (!window.wide && core.kind !== "")
                    window.listShown = false
            }
        }

        QueuePane {
            id: queue
            anchors.fill: listPlace
            placer: listPlace
            session: core
            visible: window.paneShown && !window.searchingSongs && window.listing
            HoverHandler { id: queueHover }
            onPicked: listing => window.showList(listing)
            onRun: action => window.run(action)
            onDone: pane.done()
            onOpened: file => core.open(file, core.path !== "")
            onConvertAsked: window.convertList(core.shown)
            onJoinAsked: window.joinList(core.shown)
        }

        LibraryPane {
            id: library
            anchors.fill: pane
            placer: listPlace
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
            // 引いているタブを離すと、どうなるか。Drag の受け皿（tabDrop）が決める
            property var aim: null
            onPulled: (id, title) => window.carryOut(id, title)
            onCrossed: index => {
                if (window.prefs["tabs.ask"] && window.playerAt(index))
                    closing.askFor(index, views.itemAt(index)["tabId"]) // qmllint disable missing-property
                else
                    core.close(index)
            }
        }

        // 色・字幕・音・編集などの欄を置く所。どれも 1 つずつ出る
        Placer {
            id: panelPlace
            readonly property Item panel: editor.visible ? editor : tracks.visible ? tracks : parts.visible ? parts
                                          : colors.visible ? colors : soundPane.visible ? soundPane : effectPane.visible ? effectPane : null
            readonly property real ceiling: !window.overlay || (window.edges && window.tabsOut) ? tabs.height : 0
            // 広ければ映像の横に並べる。字幕を見ながら、ずれや大きさを直せるように
            readonly property bool beside: panel !== null && panel !== soundPane && panel !== effectPane && docked
            visible: panel !== null
            place: window.prefs["panel.place"]
            spot: window.prefs["panel.spot"]
            room: Qt.rect(screen.x, ceiling, screen.width, stage.floor - ceiling)
            dockWidth: 380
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
            placer: panelPlace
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
            placer: panelPlace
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
            placer: panelPlace
            visible: window.side === "sound" && !window.editing && !window.settingsShown
            equalizer: core.equalizer
            level: {
                core.levels.revision // 測り終わるたびに読み直す
                core.path
                core.musicPath
                return core.levelOf(core.barIsVideo)
            }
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
        EffectPanel {
            id: effectPane
            anchors.fill: panelPlace
            placer: panelPlace
            visible: window.side === "effects" && window.songAlone && !window.making && !window.batching && !window.settingsShown
            deck: core.effects
            preferences: core.preferences
            onClosed: {
                window.side = ""
                stage.forceActiveFocus()
            }
        }
        ColorPanel {
            id: colors
            anchors.fill: panelPlace
            placer: panelPlace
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
            placer: panelPlace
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

        LoginStrip {
            id: login
            anchors.left: screen.left
            anchors.right: screen.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: parent.height - stage.floor
            onAnswered: (host, user, password) => {
                nas.answer(host, user, password)
                window.barPlayer?.reread()
            }
            onDone: stage.forceActiveFocus()
        }
        NasLogin {
            id: nas
            onWanted: (host, user, again) => login.ask(host, user, again)
        }

        // 変換の途中で閉じようとした時の確認。変換が終われば消える
        AskStrip {
            id: leave
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: parent.height - stage.floor
            needed: core.converting > 0
            text: qsTr("あと %1 個を変換しています。閉じると、残りは変換されません。").arg(core.converting)
            stay: qsTr("変換を続ける")
            go: qsTr("変換を止めて閉じる")
            onAccepted: window.close()
            onStayed: stage.forceActiveFocus()
        }
        // 再生中か一時停止中のものを、× で閉じようとした時の確認
        AskStrip {
            id: closing
            property int tabId: 0 // 0 なら、窓ごと閉じる
            function askFor(row: int, id: int) {
                const player = window.playerAt(row)
                const name = views.itemAt(row)["title"] // qmllint disable missing-property
                tabId = id
                confirmed = false
                text = (player.paused ? qsTr("「%1」が一時停止中です。") : qsTr("「%1」を再生中です。")).arg(name)
                    + (id === 0 ? qsTr("LVXTN を閉じますか？") : qsTr("このタブを閉じますか？"))
                ask()
            }
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: parent.height - stage.floor
            onAccepted: {
                if (tabId === 0)
                    window.close()
                else
                    core.closeApart(tabId) // 番号ではなく名札で閉じる。待つ間に並びが変わっていても間違えない
                stage.forceActiveFocus()
            }
            onStayed: stage.forceActiveFocus()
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
            peekPath: core.barIsVideo && window.prefs["video.peek"] && (window.prefs["net.peek"] || !core.isAway(core.path)) ? core.path : ""
            title: core.barIsVideo ? core.title : core.musicTitle
            musicTitle: core.hasMusic ? core.musicTitle : ""
            musicPlaying: core.musicPlaying
            song: window.songAlone && !window.making
            effects: core.effects.on
            words: window.prefs["lyrics.onEffect"]
            volume: window.loudness
            muted: window.muted
            shuffle: core.shuffle
            steps: core.canStep
            repeat: core.repeat
            range: core.rangeName
            // 編集中は、見せ方のボタンを引っ込める。編集の欄に同じものがある
            look: window.editing ? null : window.look
            animation: window.editing ? null : window.animation
            colorful: window.tint !== null && !window.editing
            sound: window.barPlayer !== null && (core.barIsVideo || core.hasMusic)
            shaped: core.equalizer.on
            colored: window.tint !== null && !window.tint.plain
            fullscreen: window.fullscreen
            low: window.overlay && window.prefs["look.seekBar"] === "bottom"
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

    // 引いて来たタブの受け皿。別の lvxtn の窓から来たものも、ここで受ける
    DropArea {
        id: tabDrop
        anchors.fill: parent
        z: 100
        keys: [carrier.kind]
        readonly property bool own: carrier.id !== 0
        property bool landed: false
        property real leftAt: 0
        // この窓の中にいる時に、Esc でやめた。「出た」と「やめた」が続けて届くことで見分ける
        function cancelled(): bool {
            return last.x >= 0 && last.y >= 0 && last.x < width && last.y < height && (containsDrag || Date.now() - leftAt < 30)
        }
        property point last: Qt.point(-1, -1)
        property var choice: null // 離した時に決まったこと
        readonly property rect whole: Qt.rect(screen.leftSide, 0, screen.width - screen.sideWidth, screen.height)

        // その位置で離すと、どうなるか。何も起きないなら null
        function judge(x: real, y: real): var {
            const add = { box: whole, text: qsTr("離すと、この窓のタブになります"), row: -1 }
            if (tabs.visible && y < tabs.height)
                return { box: own ? Qt.rect(0, 0, 0, 0) : whole, text: own ? "" : add.text, row: tabs.rowAt(x) }
            if (window.editing || window.making || window.batching || window.settingsShown)
                return own ? null : add
            const leave = views.count > 1 ? { box: whole, text: qsTr("離すと、新しい窓で開きます") } : null
            if (window.paneShown && !window.wide) // 一覧が画面を覆っている
                return own ? leave : add
            const p = screen.mapFromItem(tabDrop, x, y)
            for (let i = 0; i < views.count; ++i) {
                const view = views.itemAt(i)
                if (!view?.["shown"]) // qmllint disable missing-property
                    continue
                const box = screen.spread(view["area"]) // qmllint disable missing-property
                const u = (p.x - box.x) / box.width, v = (p.y - box.y) / box.height
                if (u < 0 || u > 1 || v < 0 || v > 1)
                    continue
                const near = [u, 1 - u, v, 1 - v]
                const side = near.indexOf(Math.min(...near))
                const id = view["tabId"] // qmllint disable missing-property
                const self = own && id === carrier.id
                if (near[side] > 0.3 || (self && core.split !== 0))
                    return own ? leave : add
                // 見ているタブを自分の上に置いた時は、となりのタブを相手にする
                return { target: self ? 0 : id, side: side, text: qsTr("離すと、ここに並べます"),
                    box: side === 0 ? Qt.rect(box.x, box.y, box.width / 2, box.height)
                       : side === 1 ? Qt.rect(box.x + box.width / 2, box.y, box.width / 2, box.height)
                       : side === 2 ? Qt.rect(box.x, box.y, box.width, box.height / 2)
                                    : Qt.rect(box.x, box.y + box.height / 2, box.width, box.height / 2) }
            }
            return own ? null : add
        }
        function follow(x: real, y: real) {
            last = Qt.point(x, y)
            tabs.aim = judge(x, y)
        }
        onEntered: drag => follow(drag.x, drag.y)
        onPositionChanged: drag => follow(drag.x, drag.y)
        onExited: {
            leftAt = Date.now()
            // 窓の外。ほかの lvxtn の上かどうかは、こちらからは分からない
            tabs.aim = own && views.count > 1
                ? { box: whole, text: qsTr("外で離すと新しい窓で開き、別の LVXTN に入れるとそちらへ移ります") } : null
        }
        onDropped: event => {
            const to = judge(event.x, event.y)
            tabs.aim = null
            if (own) { // 続きは carryOut
                choice = to
                landed = true
                event.accept(Qt.MoveAction)
                return
            }
            const packed = event.getDataAsString(carrier.kind)
            if (!window.takeTab(packed)) {
                event.accepted = false
                return
            }
            event.accept(Qt.MoveAction)
            const id = core.currentId
            if (!carrier.claim(JSON.parse(packed).slip ?? "")) { // 遅すぎて、もう新しい窓で開いている
                core.letGo(id)
                return
            }
            if (to.target !== undefined) {
                core.splitTabs(id, to.target, to.side)
                core.activateId(id)
            } else {
                window.placeTab(to.row)
            }
            window.raise()
            window.requestActivate()
        }
    }
}
