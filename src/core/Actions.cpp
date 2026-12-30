#include "Actions.h"

#include <QRegularExpression>
#include <QKeySequence>
#include <QSet>

#include <utility>

namespace {

QString withModifiers(const QString &name, int modifiers)
{
    QString text;
    if (modifiers & int(Qt::ControlModifier))
        text += QStringLiteral("Ctrl+");
    if (modifiers & int(Qt::ShiftModifier))
        text += QStringLiteral("Shift+");
    if (modifiers & int(Qt::AltModifier))
        text += QStringLiteral("Alt+");
    if (modifiers & int(Qt::MetaModifier))
        text += QStringLiteral("Meta+");
    return text + name;
}

QString key(Qt::Key k, int modifiers = 0)
{
    return Actions::fromKey(int(k), modifiers);
}

} // namespace

Actions::Actions(QObject *parent)
    : QObject(parent)
    , m_actions(defaults())
{
}

QList<Actions::Action> Actions::defaults()
{
    const auto text = [](const char *s) { return QString::fromUtf8(s); };
    const int shift = int(Qt::ShiftModifier);
    const int ctrl = int(Qt::ControlModifier);
    const int alt = int(Qt::AltModifier);
    const QString left = fromMouse(int(Qt::LeftButton), 0);
    const QString leftTwice = fromMouse(int(Qt::LeftButton), 0, true);

    return {
        {text("file.open"), tr("ファイルを開く"), Common, {key(Qt::Key_O, ctrl)}},
        {text("file.openPlace"), tr("ネットワークの場所を開く"), Common, {key(Qt::Key_L, ctrl)}},
        {text("file.openDisc"), tr("ディスクを開く"), Common, {key(Qt::Key_D, ctrl)}},
        {text("play.toggle"), tr("再生 / 一時停止"), Common, {key(Qt::Key_Space)}},
        {text("play.repeat"), tr("リピートを入れる / 切る"), Common, {key(Qt::Key_B)}},
        {text("loop.start"), tr("ここから繰り返す"), Common, {key(Qt::Key_BracketLeft)}},
        {text("loop.end"), tr("ここまでを繰り返す"), Common, {key(Qt::Key_BracketRight)}},
        {text("loop.clear"), tr("繰り返す所を消す"), Common, {key(Qt::Key_BraceLeft, shift), key(Qt::Key_BracketLeft, shift)}},
        {text("volume.up"), tr("音量を上げる"), Common, {key(Qt::Key_Up)}},
        {text("volume.down"), tr("音量を下げる"), Common, {key(Qt::Key_Down)}},
        {text("volume.mute"), tr("消音 / 元に戻す"), Common, {fromMouse(int(Qt::MiddleButton), 0)}},
        {text("window.fullscreen"), tr("全画面"), Common, {key(Qt::Key_F), leftTwice}},
        {text("window.leaveFullscreen"), tr("全画面をやめる"), Common, {key(Qt::Key_Escape)}},

        {text("file.next"), tr("次のファイル"), Common, {key(Qt::Key_PageDown)}},
        {text("file.previous"), tr("前のファイル"), Common, {key(Qt::Key_PageUp)}},
        {text("shot.seen"), tr("スクリーンショット（見たまま）"), Common, {key(Qt::Key_P)}},
        {text("shot.original"), tr("スクリーンショット（元の画）"), Common, {key(Qt::Key_P, shift)}},
        {text("sound.open"), tr("音の調整を出す / 隠す"), Common, {key(Qt::Key_E, ctrl)}},
        {text("sound.equalizer"), tr("イコライザーを入れる / 切る"), Common, {}},
        {text("sound.level"), tr("ファイルごとの音量の差をなくす / そのまま"), Common, {}},
        {text("sound.levelUp"), tr("揃える大きさを 1 dB 上げる"), Common, {}},
        {text("sound.levelDown"), tr("揃える大きさを 1 dB 下げる"), Common, {}},
        {text("color.open"), tr("色の調整を出す / 隠す"), Common, {key(Qt::Key_C)}},
        {text("color.compare"), tr("押している間、元の色を見る"), Common, {key(Qt::Key_C, shift)}},
        {text("color.brightness.down"), tr("明るさを下げる"), Common, {key(Qt::Key_1)}},
        {text("color.brightness.up"), tr("明るさを上げる"), Common, {key(Qt::Key_2)}},
        {text("color.contrast.down"), tr("コントラストを下げる"), Common, {key(Qt::Key_3)}},
        {text("color.contrast.up"), tr("コントラストを上げる"), Common, {key(Qt::Key_4)}},
        {text("color.gamma.down"), tr("ガンマを下げる"), Common, {key(Qt::Key_5)}},
        {text("color.gamma.up"), tr("ガンマを上げる"), Common, {key(Qt::Key_6)}},
        {text("color.saturation.down"), tr("鮮やかさを下げる"), Common, {key(Qt::Key_7)}},
        {text("color.saturation.up"), tr("鮮やかさを上げる"), Common, {key(Qt::Key_8)}},
        {text("color.temperature.down"), tr("冷たい色にする"), Common, {key(Qt::Key_9)}},
        {text("color.temperature.up"), tr("暖かい色にする"), Common, {key(Qt::Key_0)}},
        {text("color.hue.down"), tr("色合いを戻す側へ回す"), Common, {}},
        {text("color.hue.up"), tr("色合いを進む側へ回す"), Common, {}},
        {text("color.shadows.down"), tr("影を暗くする"), Common, {}},
        {text("color.shadows.up"), tr("影を明るくする"), Common, {}},
        {text("color.highlights.down"), tr("明るい所を抑える"), Common, {}},
        {text("color.highlights.up"), tr("明るい所を強める"), Common, {}},
        {text("color.blacks.down"), tr("黒を浮かせる"), Common, {}},
        {text("color.blacks.up"), tr("黒を締める"), Common, {}},
        {text("color.vibrance.down"), tr("自然な鮮やかさを下げる"), Common, {}},
        {text("color.vibrance.up"), tr("自然な鮮やかさを上げる"), Common, {}},
        {text("color.cast.down"), tr("緑へ寄せる"), Common, {}},
        {text("color.cast.up"), tr("赤紫へ寄せる"), Common, {}},
        {text("music.toggle"), tr("音楽を再生 / 一時停止"), Common, {}},
        {text("music.show"), tr("音楽のタブへ移る"), Common, {}},
        {text("music.next"), tr("次の曲"), Common, {}},
        {text("music.previous"), tr("前の曲"), Common, {}},
        {text("music.shuffle"), tr("シャッフルを入れる / 切る"), Common, {}},
        {text("tab.new"), tr("新しいタブ"), Common, {key(Qt::Key_T, ctrl)}},
        {text("tab.close"), tr("タブを閉じる"), Common, {key(Qt::Key_W, ctrl)}},
        {text("tab.reopen"), tr("閉じたタブを戻す"), Common, {key(Qt::Key_T, ctrl | shift)}},
        {text("tab.detach"), tr("タブを別の窓にする・戻す"), Common, {key(Qt::Key_D, ctrl | shift)}},
        {text("tab.next"), tr("次のタブ"), Common, {key(Qt::Key_Tab, ctrl)}},
        {text("tab.previous"), tr("前のタブ"), Common, {key(Qt::Key_Tab, ctrl | shift)}},
        {text("split.right"), tr("右のタブと左右に並べる"), Common, {key(Qt::Key_Right, ctrl | shift)}},
        {text("split.down"), tr("右のタブと上下に並べる"), Common, {key(Qt::Key_Down, ctrl | shift)}},
        {text("split.turn"), tr("並べ方の左右と上下を入れ替える"), Common, {key(Qt::Key_R, ctrl | shift)}},
        {text("split.leave"), tr("今のタブを分割から外す"), Common, {key(Qt::Key_Up, ctrl | shift)}},
        {text("split.end"), tr("分割を全部やめる"), Common, {key(Qt::Key_Left, ctrl | shift)}},
        {text("split.toLeft"), tr("左の画面へ移る"), Common, {key(Qt::Key_Left, ctrl)}},
        {text("split.toRight"), tr("右の画面へ移る"), Common, {key(Qt::Key_Right, ctrl)}},
        {text("split.toUp"), tr("上の画面へ移る"), Common, {key(Qt::Key_Up, ctrl)}},
        {text("split.toDown"), tr("下の画面へ移る"), Common, {key(Qt::Key_Down, ctrl)}},
        {text("library.open"), tr("曲を探す"), Common, {key(Qt::Key_F, ctrl)}},
        {text("view.list"), tr("一覧を出す / 隠す"), Common, {key(Qt::Key_L)}},
        {text("list.switch"), tr("一覧をフォルダ / プレイリストに切り替える"), Common, {key(Qt::Key_L, shift)}},
        {text("list.search"), tr("今のフォルダの中を、奥まで探す"), Common, {key(Qt::Key_F, ctrl | shift)}},
        {text("list.pictures"), tr("一覧を絵だけにする / 名前も出す"), Common, {key(Qt::Key_L, alt)}},
        {text("folder.up"), tr("上のフォルダへ"), Common, {key(Qt::Key_Left, alt)}},
        {text("folder.down"), tr("元のフォルダへ下りる"), Common, {key(Qt::Key_Right, alt)}},
        {text("view.lyrics"), tr("歌詞を出す / 隠す"), Common, {key(Qt::Key_K)}},
        {text("settings.open"), tr("設定"), Common, {key(Qt::Key_Comma, ctrl)}},
        {text("view.menu"), tr("右クリックのメニューを出す"), Common, {fromMouse(int(Qt::RightButton), 0), key(Qt::Key_Menu)}},
        {text("playlist.new"), tr("新しいプレイリスト"), Common, {key(Qt::Key_N, ctrl)}},
        {text("playlist.addNow"), tr("今の動画か曲を、今のプレイリストに足す"), Common, {key(Qt::Key_A, ctrl | shift)}},
        {text("playlist.convert"), tr("プレイリストをまとめて変換"), Common, {}},
        {text("playlist.join"), tr("プレイリストの曲をつなぐ"), Common, {}},

        {text("image.next"), tr("次の画像"), Image, {key(Qt::Key_Right), fromWheel(-1, 0)}},
        {text("image.previous"), tr("前の画像"), Image, {key(Qt::Key_Left), fromWheel(1, 0)}},
        {text("image.nextOne"), tr("1 枚だけ次へずらす（2 枚並べている時）"), Image, {key(Qt::Key_PageDown, shift)}},
        {text("image.previousOne"), tr("1 枚だけ前へずらす（2 枚並べている時）"), Image, {key(Qt::Key_PageUp, shift)}},
        {text("image.spread"), tr("1 枚ずつ / 2 枚並べる / 表紙だけ 1 枚"), Image, {key(Qt::Key_W)}},
        {text("image.pageWay"), tr("右へめくる / 左へめくる"), Image, {key(Qt::Key_W, shift)}},
        {text("image.slideshow"), tr("スライドショーを始める / 止める"), Image, {key(Qt::Key_S)}},
        {text("image.zoomIn"), tr("拡大（画像）"), Image, {fromWheel(1, ctrl), fromWheel(1, alt), key(Qt::Key_Plus)}},
        {text("image.zoomOut"), tr("縮小（画像）"), Image, {fromWheel(-1, ctrl), fromWheel(-1, alt), key(Qt::Key_Minus)}},
        {text("image.fit"), tr("窓に合わせる"), Image, {key(Qt::Key_0, ctrl)}},
        {text("image.actual"), tr("等倍"), Image, {key(Qt::Key_1, ctrl)}},
        {text("image.centre"), tr("真ん中に戻す"), Image, {key(Qt::Key_2, ctrl)}},
        {text("image.reset"), tr("変えたものを全部元に戻す"), Image, {key(Qt::Key_Q)}},
        {text("image.pan"), tr("見る場所を動かす"), Image, {fromDrag(int(Qt::LeftButton), 0)}},
        {text("image.enhance"), tr("輪郭を整える / そのまま"), Image, {key(Qt::Key_Q, shift)}},
        {text("image.ai"), tr("AI で細かく描き直す / そのまま"), Image, {key(Qt::Key_H)}},
        {text("image.aiKind"), tr("写真向けの AI / イラスト向けの AI"), Image, {key(Qt::Key_H, int(Qt::AltModifier))}},
        {text("image.aiCompare"), tr("押している間、描き直す前を見る"), Image, {key(Qt::Key_H, ctrl)}},
        {text("image.rotateRight"), tr("右に回転"), Image, {key(Qt::Key_R)}},
        {text("image.rotateLeft"), tr("左に回転"), Image, {key(Qt::Key_R, shift)}},
        {text("image.flipH"), tr("左右を反転"), Image, {key(Qt::Key_Right, shift), key(Qt::Key_Left, shift), key(Qt::Key_H, shift)}},
        {text("image.flipV"), tr("上下を反転"), Image, {key(Qt::Key_Up, shift), key(Qt::Key_Down, shift), key(Qt::Key_V, shift)}},
        {text("image.animate"), tr("動く画像を再生 / 停止"), Image, {left}},
        {text("image.nextFrame"), tr("コマ送り（動く画像）"), Image, {key(Qt::Key_Period)}},
        {text("image.previousFrame"), tr("コマ戻し（動く画像）"), Image, {key(Qt::Key_Comma)}},

        {text("edit.open"), tr("画像を編集する"), Image, {key(Qt::Key_E)}},
        {text("image.batch"), tr("画像をまとめて変える"), Common, {key(Qt::Key_E, ctrl | shift)}},
        {text("edit.close"), tr("編集を終える"), ImageEdit, {key(Qt::Key_Escape), key(Qt::Key_E)}},
        {text("edit.save"), tr("別名で保存"), ImageEdit, {key(Qt::Key_S, ctrl)}},
        {text("edit.undo"), tr("1 つ戻す"), ImageEdit, {key(Qt::Key_Z, ctrl)}},
        {text("edit.redo"), tr("戻したのをやり直す"), ImageEdit, {key(Qt::Key_Z, ctrl | shift), key(Qt::Key_Y, ctrl)}},
        {text("edit.rotateRight"), tr("右に回す（編集）"), ImageEdit, {key(Qt::Key_R)}},
        {text("edit.rotateLeft"), tr("左に回す（編集）"), ImageEdit, {key(Qt::Key_R, shift)}},
        {text("edit.flipH"), tr("左右を反転（編集）"), ImageEdit, {key(Qt::Key_H, shift)}},
        {text("edit.flipV"), tr("上下を反転（編集）"), ImageEdit, {key(Qt::Key_V, shift)}},
        {text("edit.tiltLeft"), tr("左に少し傾ける"), ImageEdit, {key(Qt::Key_BracketLeft)}},
        {text("edit.tiltRight"), tr("右に少し傾ける"), ImageEdit, {key(Qt::Key_BracketRight)}},
        {text("edit.crop"), tr("切り抜き"), ImageEdit, {key(Qt::Key_1)}},
        {text("edit.text"), tr("文字を置く"), ImageEdit, {key(Qt::Key_2)}},
        {text("edit.line"), tr("線を引く"), ImageEdit, {key(Qt::Key_3)}},
        {text("edit.arrow"), tr("矢印を引く"), ImageEdit, {key(Qt::Key_4)}},
        {text("edit.blur"), tr("ぼかす"), ImageEdit, {key(Qt::Key_5)}},
        {text("edit.mosaic"), tr("モザイクをかける"), ImageEdit, {key(Qt::Key_6)}},
        {text("edit.remove"), tr("選んだものを消す"), ImageEdit, {key(Qt::Key_Delete), key(Qt::Key_Backspace)}},
        {text("edit.compare"), tr("押している間、出来上がりを見る"), ImageEdit, {key(Qt::Key_C, shift)}},
        {text("edit.brighter"), tr("明るくする（編集）"), ImageEdit, {}},
        {text("edit.darker"), tr("暗くする（編集）"), ImageEdit, {}},
        {text("edit.zoomIn"), tr("拡大（編集）"), ImageEdit, {fromWheel(1, ctrl), key(Qt::Key_Plus)}},
        {text("edit.zoomOut"), tr("縮小（編集）"), ImageEdit, {fromWheel(-1, ctrl), key(Qt::Key_Minus)}},
        {text("edit.fit"), tr("窓に合わせる（編集）"), ImageEdit, {key(Qt::Key_0)}},
        {text("edit.pan"), tr("見る場所を動かす（編集）"), ImageEdit, {fromDrag(int(Qt::RightButton), 0), fromDrag(int(Qt::MiddleButton), 0)}},

        {text("effect.toggle"), tr("エフェクトを入れる / 切る"), Song, {key(Qt::Key_V)}},
        {text("effect.open"), tr("エフェクトの欄を出す / 隠す"), Song, {key(Qt::Key_G)}},
        {text("effect.next"), tr("次のエフェクト"), Song, {key(Qt::Key_N)}},
        {text("effect.previous"), tr("前のエフェクト"), Song, {key(Qt::Key_N, shift)}},
        {text("effect.random"), tr("エフェクトをランダムに替える / そのまま"), Song, {key(Qt::Key_R)}},

        {text("playlist.play"), tr("選んだ曲を鳴らす"), Music, {key(Qt::Key_Return), key(Qt::Key_Enter)}},
        {text("playlist.selectUp"), tr("上の曲を選ぶ"), Music, {key(Qt::Key_Up)}},
        {text("playlist.selectDown"), tr("下の曲を選ぶ"), Music, {key(Qt::Key_Down)}},
        {text("playlist.selectAll"), tr("全部の曲を選ぶ"), Music, {key(Qt::Key_A, ctrl)}},
        {text("playlist.moveUp"), tr("選んだ曲を上へ"), Music, {key(Qt::Key_Up, int(Qt::AltModifier))}},
        {text("playlist.moveDown"), tr("選んだ曲を下へ"), Music, {key(Qt::Key_Down, int(Qt::AltModifier))}},
        {text("playlist.remove"), tr("選んだ曲を外す"), Music, {key(Qt::Key_Delete)}},
        {text("playlist.findMissing"), tr("見つからない曲を探す"), Music, {}},

        {text("song.toggle"), tr("再生 / 一時停止（音楽のタブ）"), Song, {left}},
        {text("video.toggle"), tr("動画を再生 / 一時停止"), Video, {left}},
        {text("video.back"), tr("戻る（スキップ 1）"), Video, {fromWheel(-1, shift), key(Qt::Key_Left)}},
        {text("video.forward"), tr("進む（スキップ 1）"), Video, {fromWheel(1, shift), key(Qt::Key_Right)}},
        {text("video.jumpBack"), tr("戻る（スキップ 2）"), Video, {fromWheel(-1, 0)}},
        {text("video.jumpForward"), tr("進む（スキップ 2）"), Video, {fromWheel(1, 0)}},
        {text("video.fineBack"), tr("戻る（スキップ 3）"), Video, {fromWheel(-1, alt)}},
        {text("video.fineForward"), tr("進む（スキップ 3）"), Video, {fromWheel(1, alt)}},
        {text("video.volumeUp"), tr("音量を上げる（動画）"), Video, {fromWheel(1, ctrl | alt)}},
        {text("video.volumeDown"), tr("音量を下げる（動画）"), Video, {fromWheel(-1, ctrl | alt)}},
        {text("video.restart"), tr("最初から"), Video, {key(Qt::Key_Home)}},
        {text("video.nextSection"), tr("次の区切り"), Video, {key(Qt::Key_PageDown, shift)}},
        {text("video.previousSection"), tr("前の区切り"), Video, {key(Qt::Key_PageUp, shift)}},
        {text("video.sections"), tr("区切りの一覧を出す / 隠す"), Video, {key(Qt::Key_G)}},
        {text("video.loopSection"), tr("今の区切りを繰り返す / やめる"), Video, {key(Qt::Key_G, shift)}},
        {text("video.addSection"), tr("今の位置に区切りを足す"), Video, {key(Qt::Key_G, ctrl)}},
        {text("video.loopPoints"), tr("A-B を繰り返す（始め → 終わり → やめる）"), Video, {key(Qt::Key_I)}},
        {text("video.zoomIn"), tr("拡大（動画）"), Video,
         {fromWheel(1, ctrl), key(Qt::Key_Plus)}},
        {text("video.zoomOut"), tr("縮小（動画）"), Video, {fromWheel(-1, ctrl), key(Qt::Key_Minus)}},
        {text("video.fit"), tr("窓に合わせる（動画）"), Video, {key(Qt::Key_0, ctrl)}},
        {text("video.actual"), tr("等倍（動画）"), Video, {key(Qt::Key_1, ctrl)}},
        {text("video.centre"), tr("真ん中に戻す（動画）"), Video, {key(Qt::Key_2, ctrl)}},
        {text("video.reset"), tr("変えたものを全部元に戻す（動画）"), Video, {key(Qt::Key_Q)}},
        {text("video.pan"), tr("見る場所を動かす（動画）"), Video, {fromDrag(int(Qt::LeftButton), 0)}},
        {text("video.enhance"), tr("輪郭を整える / そのまま（動画）"), Video, {key(Qt::Key_Q, shift)}},
        {text("video.ai"), tr("AI で細かく描き直す / そのまま（動画）"), Video, {key(Qt::Key_H)}},
        {text("video.aiKind"), tr("実写向けの AI / アニメ向けの AI"), Video, {key(Qt::Key_H, int(Qt::AltModifier))}},
        {text("video.aiCompare"), tr("押している間、描き直す前を見る（動画）"), Video, {key(Qt::Key_H, ctrl)}},
        {text("video.rotateRight"), tr("右に回転（動画）"), Video, {key(Qt::Key_R)}},
        {text("video.rotateLeft"), tr("左に回転（動画）"), Video, {key(Qt::Key_R, shift)}},
        {text("video.flipH"), tr("左右を反転（動画）"), Video, {key(Qt::Key_Right, shift), key(Qt::Key_Left, shift), key(Qt::Key_H, shift)}},
        {text("video.flipV"), tr("上下を反転（動画）"), Video, {key(Qt::Key_Up, shift), key(Qt::Key_Down, shift), key(Qt::Key_V, shift)}},
        {text("video.tracks"), tr("字幕と音声の設定を出す / 隠す"), Video, {key(Qt::Key_T)}},
        {text("video.nextSubtitle"), tr("次の字幕"), Video, {key(Qt::Key_V)}},
        {text("video.nextAudio"), tr("次の音声"), Video, {key(Qt::Key_B, shift)}},
        {text("video.subtitleEarlier"), tr("字幕を 0.1 秒早く"), Video, {key(Qt::Key_Z)}},
        {text("video.subtitleLater"), tr("字幕を 0.1 秒遅く"), Video, {key(Qt::Key_X)}},
        {text("video.aspect"), tr("縦横比を替える"), Video, {key(Qt::Key_A)}},
        {text("video.slower"), tr("遅くする"), Video, {key(Qt::Key_Less, shift), key(Qt::Key_Comma, shift)}},
        {text("video.faster"), tr("速くする"), Video, {key(Qt::Key_Greater, shift), key(Qt::Key_Period, shift)}},
        {text("video.normalSpeed"), tr("速さを戻す"), Video, {key(Qt::Key_Backspace)}},
        {text("video.nextFrame"), tr("コマ送り"), Video, {key(Qt::Key_Period)}},
        {text("video.previousFrame"), tr("コマ戻し"), Video, {key(Qt::Key_Comma)}},
        {text("video.discMenu"), tr("ディスクのメニューへ"), Video, {key(Qt::Key_M)}},

        {text("lyrics.make"), tr("歌詞に時刻を付ける"), Common, {key(Qt::Key_K, ctrl)}},
        {text("making.mark"), tr("時刻を付ける"), LyricMaking, {key(Qt::Key_Space)}},
        {text("making.finish"), tr("歌い終わりを付ける"), LyricMaking, {key(Qt::Key_Return), key(Qt::Key_Enter)}},
        {text("making.undo"), tr("1 つ戻して、少し前から聴く"), LyricMaking, {key(Qt::Key_Backspace), key(Qt::Key_Z, ctrl)}},
        {text("making.toggle"), tr("再生 / 一時停止（歌詞作り）"), LyricMaking, {key(Qt::Key_P)}},
        {text("making.back"), tr("2 秒戻る"), LyricMaking, {key(Qt::Key_Left)}},
        {text("making.forward"), tr("2 秒進む"), LyricMaking, {key(Qt::Key_Right)}},
        {text("making.up"), tr("前の行へ"), LyricMaking, {key(Qt::Key_Up)}},
        {text("making.down"), tr("次の行へ"), LyricMaking, {key(Qt::Key_Down)}},
        {text("making.earlier"), tr("付けた時刻を 0.01 秒早く"), LyricMaking, {key(Qt::Key_BracketLeft)}},
        {text("making.later"), tr("付けた時刻を 0.01 秒遅く"), LyricMaking, {key(Qt::Key_BracketRight)}},
        {text("making.muchEarlier"), tr("付けた時刻を 0.1 秒早く"), LyricMaking, {key(Qt::Key_BraceLeft, shift), key(Qt::Key_BracketLeft, shift)}},
        {text("making.muchLater"), tr("付けた時刻を 0.1 秒遅く"), LyricMaking, {key(Qt::Key_BraceRight, shift), key(Qt::Key_BracketRight, shift)}},
        {text("making.clear"), tr("今の行の時刻を消す"), LyricMaking, {key(Qt::Key_Delete)}},
        {text("making.save"), tr("歌詞を保存"), LyricMaking, {key(Qt::Key_S, ctrl)}},
        {text("making.close"), tr("歌詞作りを終える"), LyricMaking, {key(Qt::Key_Escape)}},

        {text("song.edit"), tr("曲を編集する"), Song, {key(Qt::Key_E)}},
        {text("cutting.toggle"), tr("再生 / 一時停止（曲の編集）"), SongEditing, {key(Qt::Key_Space), key(Qt::Key_P)}},
        {text("cutting.back"), tr("2 秒戻る（曲の編集）"), SongEditing, {key(Qt::Key_Left)}},
        {text("cutting.forward"), tr("2 秒進む（曲の編集）"), SongEditing, {key(Qt::Key_Right)}},
        {text("cutting.from"), tr("今の位置から選ぶ"), SongEditing, {key(Qt::Key_BracketLeft)}},
        {text("cutting.to"), tr("今の位置まで選ぶ"), SongEditing, {key(Qt::Key_BracketRight)}},
        {text("cutting.remove"), tr("選んだ所を消す"), SongEditing, {key(Qt::Key_Delete), key(Qt::Key_Backspace)}},
        {text("cutting.keep"), tr("選んだ所を残す"), SongEditing, {key(Qt::Key_K)}},
        {text("cutting.seam"), tr("近くのつなぎ目を聴く"), SongEditing, {key(Qt::Key_T)}},
        {text("cutting.undo"), tr("1 つ戻す（曲の編集）"), SongEditing, {key(Qt::Key_Z, ctrl)}},
        {text("cutting.redo"), tr("戻したのをやり直す（曲の編集）"), SongEditing, {key(Qt::Key_Z, ctrl | shift), key(Qt::Key_Y, ctrl)}},
        {text("cutting.zoomIn"), tr("波形を拡大"), SongEditing, {fromWheel(1, ctrl), key(Qt::Key_Plus)}},
        {text("cutting.zoomOut"), tr("波形を縮小"), SongEditing, {fromWheel(-1, ctrl), key(Qt::Key_Minus)}},
        {text("cutting.whole"), tr("波形の全体を見る"), SongEditing, {key(Qt::Key_0)}},
        {text("cutting.viewBack"), tr("波形の前の方を見る"), SongEditing, {fromWheel(-1, 0)}},
        {text("cutting.viewForward"), tr("波形の後ろの方を見る"), SongEditing, {fromWheel(1, 0)}},
        {text("cutting.save"), tr("別名で書き出す"), SongEditing, {key(Qt::Key_S, ctrl)}},
        {text("cutting.close"), tr("曲の編集を終える"), SongEditing, {key(Qt::Key_Escape), key(Qt::Key_E)}},

        {text("disc.up"), tr("メニュー: 上"), DiscMenu, {key(Qt::Key_Up)}},
        {text("disc.down"), tr("メニュー: 下"), DiscMenu, {key(Qt::Key_Down)}},
        {text("disc.left"), tr("メニュー: 左"), DiscMenu, {key(Qt::Key_Left)}},
        {text("disc.right"), tr("メニュー: 右"), DiscMenu, {key(Qt::Key_Right)}},
        {text("disc.select"), tr("メニュー: 決定"), DiscMenu,
         {key(Qt::Key_Return), key(Qt::Key_Enter), key(Qt::Key_Space)}},
        {text("disc.click"), tr("メニュー: 指した所を決定"), DiscMenu, {left, leftTwice}},
        {text("disc.previous"), tr("メニュー: 戻る"), DiscMenu, {key(Qt::Key_Backspace)}},
    };
}

QString Actions::fromKey(int k, int modifiers)
{
    switch (k) {
    case 0:
    case Qt::Key_unknown:
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
        return {};
    case Qt::Key_Backtab:
        k = Qt::Key_Tab;
        modifiers |= int(Qt::ShiftModifier);
        break;
    case Qt::Key_Plus: // Shift を押して打つキーボードと、押さずに打てる数字キーを、同じ「+」にする
        modifiers &= ~int(Qt::ShiftModifier);
        break;
    default:
        break;
    }
    return withModifiers(QKeySequence(k).toString(QKeySequence::PortableText), modifiers);
}

QString Actions::fromMouse(int button, int modifiers, bool doubleClick)
{
    QString name;
    switch (button) {
    case Qt::LeftButton:
        name = QStringLiteral("MouseLeft");
        break;
    case Qt::RightButton:
        name = QStringLiteral("MouseRight");
        break;
    case Qt::MiddleButton:
        name = QStringLiteral("MouseMiddle");
        break;
    case Qt::BackButton:
        name = QStringLiteral("MouseBack");
        break;
    case Qt::ForwardButton:
        name = QStringLiteral("MouseForward");
        break;
    default:
        name = QStringLiteral("Mouse%1").arg(button);
        break;
    }
    if (doubleClick)
        name += QStringLiteral("Double");
    return withModifiers(name, modifiers);
}

QString Actions::fromDrag(int button, int modifiers)
{
    const QString name = fromMouse(button, 0);
    return name.isEmpty() ? QString() : withModifiers(name + QStringLiteral("Drag"), modifiers);
}

QString Actions::fromWheel(int delta, int modifiers)
{
    if (delta == 0)
        return {};
    return withModifiers(delta > 0 ? QStringLiteral("WheelUp") : QStringLiteral("WheelDown"), modifiers);
}

namespace {
// マウスの部分が始まる所。キーだけなら -1
qsizetype mousePart(const QString &input)
{
    static const QRegularExpression mouse(QStringLiteral("(?:^|\\+)((?:Wheel|Mouse)\\w+)$"));
    return mouse.match(input).capturedStart(1);
}

QString withoutWin(QString input)
{
    static const QRegularExpression win(QStringLiteral("^((?:Ctrl\\+|Shift\\+|Alt\\+)*)Meta\\+(?=.)"));
    return input.replace(win, QStringLiteral("\\1"));
}
} // namespace

void Actions::hold(int k)
{
    m_held = fromKey(k, 0);
    m_heldUsed = false;
}

QString Actions::holding(const QString &input) const
{
    const qsizetype at = m_held.isEmpty() ? -1 : mousePart(input);
    return at < 0 ? input : input.left(at) + m_held + QLatin1Char('+') + input.mid(at);
}

bool Actions::leads(const QString &input) const
{
    if (input.isEmpty())
        return false;
    const QString head = input + QLatin1Char('+');
    for (const Action &action : m_actions) {
        for (const QString &one : action.inputs) {
            if (one.startsWith(head) && mousePart(one) == head.size())
                return true;
        }
    }
    const QString plain = withoutWin(input);
    return plain != input && search(Common, input).isEmpty() && leads(plain);
}

QString Actions::lookup(int context, const QString &input) const
{
    if (const QString both = holding(input); both != input) {
        if (const QString action = search(context, both); !action.isEmpty()) {
            m_heldUsed = true;
            return action;
        }
    }
    if (const QString action = search(context, input); !action.isEmpty())
        return action;
    // Win が一緒に押されていても、残りが合っていれば動かす。Win を付けた割り当てがあれば、上で先に当たる
    const QString plain = withoutWin(input);
    return plain == input ? QString() : lookup(context, plain);
}

QString Actions::search(int context, const QString &input) const
{
    if (input.isEmpty())
        return {};
    QString common;
    for (const Action &action : m_actions) {
        if (!action.inputs.contains(input))
            continue;
        if (action.context == context)
            return action.id;
        if (action.context == Common)
            common = action.id;
    }
    return common;
}

QString Actions::turned(const QString &action, const QString &input)
{
    const QString last = input.section(QLatin1Char('+'), -1);
    if (last != QLatin1String("Left") && last != QLatin1String("Right"))
        return action; // ホイールや PageDown には、左右が無い
    if (action.startsWith(QLatin1String("image.next")) && action != QLatin1String("image.nextFrame"))
        return QStringLiteral("image.previous") + action.mid(10);
    if (action.startsWith(QLatin1String("image.previous")) && action != QLatin1String("image.previousFrame"))
        return QStringLiteral("image.next") + action.mid(14);
    return action;
}

QStringList Actions::ids() const
{
    QStringList result;
    for (const Action &action : m_actions)
        result << action.id;
    return result;
}

const Actions::Action *Actions::find(const QString &id) const
{
    for (const Action &action : m_actions) {
        if (action.id == id)
            return &action;
    }
    return nullptr;
}

QString Actions::label(const QString &id) const
{
    const Action *action = find(id);
    return action ? action->label : QString();
}

QStringList Actions::inputs(const QString &id) const
{
    const Action *action = find(id);
    return action ? action->inputs : QStringList();
}

QStringList Actions::bind(const QString &id, const QString &input, bool replace)
{
    const Action *target = find(id);
    if (!target || input.isEmpty() || target->inputs.contains(input))
        return {};

    const Context context = target->context;
    QStringList conflicts;
    for (const Action &action : m_actions) {
        if (action.context == context && action.inputs.contains(input))
            conflicts << action.id;
    }
    if (!conflicts.isEmpty() && !replace)
        return conflicts;

    for (Action &action : m_actions) {
        if (conflicts.contains(action.id))
            action.inputs.removeAll(input);
        if (action.id == id)
            action.inputs << input;
    }
    emit bindingsChanged();
    return {};
}

void Actions::unbind(const QString &id, const QString &input)
{
    for (Action &action : m_actions) {
        if (action.id == id && action.inputs.removeAll(input) > 0)
            emit bindingsChanged();
    }
}

void Actions::resetToDefaults()
{
    m_actions = defaults();
    emit bindingsChanged();
}

const Actions::Action &Actions::original(const QString &id)
{
    static const QList<Action> list = defaults();
    static const Action none{};
    for (const Action &action : list) {
        if (action.id == id)
            return action;
    }
    return none;
}

bool Actions::isDefault(const QString &id) const
{
    // 外して付け直すと順番が変わる。中身が同じなら、最初のまま
    QStringList now = inputs(id);
    QStringList first = original(id).inputs;
    now.sort();
    first.sort();
    return now == first;
}

QStringList Actions::reset(const QString &id, bool replace)
{
    const Action *target = find(id);
    if (!target)
        return {};
    const QStringList wanted = original(id).inputs;
    QStringList conflicts;
    for (const Action &action : std::as_const(m_actions)) {
        if (action.id == id || action.context != target->context)
            continue;
        for (const QString &input : wanted) {
            if (action.inputs.contains(input) && !conflicts.contains(action.id))
                conflicts << action.id;
        }
    }
    if (!conflicts.isEmpty() && !replace)
        return conflicts;
    for (Action &action : m_actions) {
        if (action.id == id) {
            action.inputs = wanted;
        } else if (conflicts.contains(action.id)) {
            for (const QString &input : wanted)
                action.inputs.removeAll(input);
        }
    }
    emit bindingsChanged();
    return {};
}

QString Actions::describe(const QString &input)
{
    static const QList<std::pair<QString, QString>> names{
        {QStringLiteral("MouseLeftDouble"), tr("左ダブルクリック")},
        {QStringLiteral("MouseRightDouble"), tr("右ダブルクリック")},
        {QStringLiteral("MouseMiddleDouble"), tr("中ダブルクリック")},
        {QStringLiteral("MouseLeftDrag"), tr("左ドラッグ")},
        {QStringLiteral("MouseRightDrag"), tr("右ドラッグ")},
        {QStringLiteral("MouseMiddleDrag"), tr("中ドラッグ")},
        {QStringLiteral("MouseLeft"), tr("左クリック")},
        {QStringLiteral("MouseRight"), tr("右クリック")},
        {QStringLiteral("MouseMiddle"), tr("中クリック")},
        {QStringLiteral("MouseBack"), tr("マウスの戻るボタン")},
        {QStringLiteral("MouseForward"), tr("マウスの進むボタン")},
        {QStringLiteral("WheelUp"), tr("ホイール上")},
        {QStringLiteral("WheelDown"), tr("ホイール下")},
        {QStringLiteral("Left"), QStringLiteral("←")},
        {QStringLiteral("Right"), QStringLiteral("→")},
        {QStringLiteral("Up"), QStringLiteral("↑")},
        {QStringLiteral("Down"), QStringLiteral("↓")},
        {QStringLiteral("PgUp"), QStringLiteral("PageUp")},
        {QStringLiteral("PgDown"), QStringLiteral("PageDown")},
    };
    // 「Ctrl++」のように、+ そのもののこともあるので、前から外していく
    QString rest = input;
    QString text;
    for (const char *modifier : {"Ctrl+", "Shift+", "Alt+", "Meta+"}) {
        const QLatin1String word(modifier);
        if (rest.size() > word.size() && rest.startsWith(word)) {
            text += (word == QLatin1String("Meta+") ? QStringLiteral("Win") : QString(word).chopped(1)) + QStringLiteral(" + ");
            rest.remove(0, word.size());
        }
    }
    if (const qsizetype at = mousePart(rest); at > 1) // 押したままのキーと、マウス
        return text + describe(rest.left(at - 1)) + QStringLiteral(" + ") + describe(rest.mid(at));
    for (const auto &[name, label] : names) {
        if (rest == name)
            return text + label;
    }
    return text + rest;
}

QString Actions::scene(const QString &id) const
{
    const Action *action = find(id);
    return sceneName(action ? action->context : Common);
}

QString Actions::sceneName(Context context)
{
    switch (context) {
    case Video:
        return tr("動画");
    case Image:
        return tr("画像");
    case ImageEdit:
        return tr("画像の編集");
    case Music:
        return tr("プレイリスト");
    case Song:
        return tr("音楽のタブ");
    case LyricMaking:
        return tr("歌詞作り");
    case SongEditing:
        return tr("曲の編集");
    case DiscMenu:
        return tr("ディスクのメニュー");
    case Common:
        break;
    }
    return tr("いつでも");
}

Actions::Context Actions::shelf(const QString &id) const
{
    const Action *action = find(id);
    switch (action ? action->context : Common) {
    case Video:
    case DiscMenu:
        return Video;
    case Image:
    case ImageEdit:
        return Image;
    case Music:
    case Song:
    case LyricMaking:
    case SongEditing:
        return Music;
    case Common:
        break;
    }
    for (const char *word : {"music.", "playlist.", "library.", "lyrics.", "view.lyrics"}) {
        if (id.startsWith(QLatin1String(word)))
            return Music;
    }
    return id.startsWith(QLatin1String("image.")) ? Image : Common;
}

QStringList Actions::hiddenBy(const QString &id, const QString &input) const
{
    QStringList result;
    const Action *target = find(id);
    if (!target || target->context != Common)
        return result;
    for (const Action &action : m_actions) {
        if (action.context != Common && action.inputs.contains(input))
            result << action.id;
    }
    return result;
}

QVariantMap Actions::changes() const
{
    QVariantMap result;
    for (const Action &action : m_actions) {
        if (!isDefault(action.id))
            result.insert(action.id, action.inputs);
    }
    return result;
}

void Actions::applyChanges(const QVariantMap &changes)
{
    m_actions = defaults();
    QSet<std::pair<int, QString>> taken;
    for (Action &action : m_actions) {
        if (!changes.contains(action.id))
            continue;
        action.inputs.clear();
        const QStringList wanted = changes.value(action.id).toStringList();
        for (QString input : wanted) {
            if (input.endsWith(QLatin1String("Shift++"))) // 前の版では「+」と分けていた
                input = input.chopped(7) + QLatin1Char('+');
            const std::pair<int, QString> place(action.context, input);
            if (input.isEmpty() || taken.contains(place))
                continue;
            taken.insert(place);
            action.inputs << input;
        }
    }
    // 新しい版で増えた最初の割り当てより、自分で決めたものを優先する
    for (Action &action : m_actions) {
        if (!changes.contains(action.id)) {
            action.inputs.removeIf(
                [&](const QString &input) { return taken.contains(std::pair<int, QString>(action.context, input)); });
        }
    }
    emit bindingsChanged();
}
