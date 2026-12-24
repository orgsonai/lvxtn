#include "Actions.h"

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
    const QString left = fromMouse(int(Qt::LeftButton), 0);
    const QString leftTwice = fromMouse(int(Qt::LeftButton), 0, true);

    return {
        {text("file.open"), text("ファイルを開く"), Common, {key(Qt::Key_O, ctrl)}},
        {text("file.openDisc"), text("ディスクを開く"), Common, {key(Qt::Key_D, ctrl)}},
        {text("play.toggle"), text("再生 / 一時停止"), Common, {key(Qt::Key_Space)}},
        {text("volume.up"), text("音量を上げる"), Common, {key(Qt::Key_Up)}},
        {text("volume.down"), text("音量を下げる"), Common, {key(Qt::Key_Down)}},
        {text("volume.mute"), text("消音 / 元に戻す"), Common, {fromMouse(int(Qt::MiddleButton), 0)}},
        {text("window.fullscreen"), text("全画面"), Common, {key(Qt::Key_F), leftTwice}},
        {text("window.leaveFullscreen"), text("全画面をやめる"), Common, {key(Qt::Key_Escape)}},

        {text("file.next"), text("次のファイル"), Common, {key(Qt::Key_PageDown)}},
        {text("file.previous"), text("前のファイル"), Common, {key(Qt::Key_PageUp)}},
        {text("shot.seen"), text("スクリーンショット（見たまま）"), Common, {key(Qt::Key_P)}},
        {text("shot.original"), text("スクリーンショット（元の画）"), Common, {key(Qt::Key_P, shift)}},
        {text("sound.open"), text("音の調整を出す / 隠す"), Common, {key(Qt::Key_E, ctrl)}},
        {text("sound.equalizer"), text("イコライザーを入れる / 切る"), Common, {}},
        {text("color.open"), text("色の調整を出す / 隠す"), Common, {key(Qt::Key_C)}},
        {text("color.compare"), text("押している間、元の色を見る"), Common, {key(Qt::Key_C, shift)}},
        {text("music.toggle"), text("音楽を再生 / 一時停止"), Common, {}},
        {text("music.next"), text("次の曲"), Common, {}},
        {text("music.previous"), text("前の曲"), Common, {}},
        {text("music.shuffle"), text("シャッフルを入れる / 切る"), Common, {}},
        {text("tab.new"), text("新しいタブ"), Common, {key(Qt::Key_T, ctrl)}},
        {text("tab.close"), text("タブを閉じる"), Common, {key(Qt::Key_W, ctrl)}},
        {text("tab.reopen"), text("閉じたタブを戻す"), Common, {key(Qt::Key_T, ctrl | shift)}},
        {text("tab.next"), text("次のタブ"), Common, {key(Qt::Key_Tab, ctrl)}},
        {text("tab.previous"), text("前のタブ"), Common, {key(Qt::Key_Tab, ctrl | shift)}},
        {text("library.open"), text("曲を探す"), Common, {key(Qt::Key_F, ctrl)}},
        {text("view.list"), text("一覧を出す / 隠す"), Common, {key(Qt::Key_L)}},
        {text("view.lyrics"), text("歌詞を出す / 隠す"), Common, {key(Qt::Key_K)}},
        {text("settings.open"), text("設定"), Common, {key(Qt::Key_Comma, ctrl)}},
        {text("playlist.new"), text("新しいプレイリスト"), Common, {key(Qt::Key_N, ctrl)}},

        {text("image.next"), text("次の画像"), Image, {key(Qt::Key_Right), fromWheel(-1, 0)}},
        {text("image.previous"), text("前の画像"), Image, {key(Qt::Key_Left), fromWheel(1, 0)}},
        {text("image.slideshow"), text("スライドショーを始める / 止める"), Image, {key(Qt::Key_S)}},
        {text("image.zoomIn"), text("拡大"), Image, {fromWheel(1, ctrl), key(Qt::Key_Plus), key(Qt::Key_Plus, shift)}},
        {text("image.zoomOut"), text("縮小"), Image, {fromWheel(-1, ctrl), key(Qt::Key_Minus)}},
        {text("image.fit"), text("窓に合わせる"), Image, {key(Qt::Key_0)}},
        {text("image.actual"), text("等倍"), Image, {key(Qt::Key_1)}},
        {text("image.pan"), text("見る場所を動かす"), Image, {fromDrag(int(Qt::LeftButton), 0)}},
        {text("image.enhance"), text("輪郭を整える / そのまま"), Image, {key(Qt::Key_Q)}},
        {text("image.rotateRight"), text("右に回転"), Image, {key(Qt::Key_R)}},
        {text("image.rotateLeft"), text("左に回転"), Image, {key(Qt::Key_R, shift)}},
        {text("image.flipH"), text("左右を反転"), Image, {key(Qt::Key_H, shift)}},
        {text("image.flipV"), text("上下を反転"), Image, {key(Qt::Key_V, shift)}},
        {text("image.animate"), text("動く画像を再生 / 停止"), Image, {left}},
        {text("image.nextFrame"), text("コマ送り（動く画像）"), Image, {key(Qt::Key_Period)}},
        {text("image.previousFrame"), text("コマ戻し（動く画像）"), Image, {key(Qt::Key_Comma)}},

        {text("edit.open"), text("画像を編集する"), Image, {key(Qt::Key_E)}},
        {text("image.batch"), text("画像をまとめて変える"), Common, {key(Qt::Key_E, ctrl | shift)}},
        {text("edit.close"), text("編集を終える"), ImageEdit, {key(Qt::Key_Escape), key(Qt::Key_E)}},
        {text("edit.save"), text("別名で保存"), ImageEdit, {key(Qt::Key_S, ctrl)}},
        {text("edit.undo"), text("1 つ戻す"), ImageEdit, {key(Qt::Key_Z, ctrl)}},
        {text("edit.redo"), text("戻したのをやり直す"), ImageEdit, {key(Qt::Key_Z, ctrl | shift), key(Qt::Key_Y, ctrl)}},
        {text("edit.rotateRight"), text("右に回す（編集）"), ImageEdit, {key(Qt::Key_R)}},
        {text("edit.rotateLeft"), text("左に回す（編集）"), ImageEdit, {key(Qt::Key_R, shift)}},
        {text("edit.flipH"), text("左右を反転（編集）"), ImageEdit, {key(Qt::Key_H, shift)}},
        {text("edit.flipV"), text("上下を反転（編集）"), ImageEdit, {key(Qt::Key_V, shift)}},
        {text("edit.tiltLeft"), text("左に少し傾ける"), ImageEdit, {key(Qt::Key_BracketLeft)}},
        {text("edit.tiltRight"), text("右に少し傾ける"), ImageEdit, {key(Qt::Key_BracketRight)}},
        {text("edit.crop"), text("切り抜き"), ImageEdit, {key(Qt::Key_1)}},
        {text("edit.text"), text("文字を置く"), ImageEdit, {key(Qt::Key_2)}},
        {text("edit.line"), text("線を引く"), ImageEdit, {key(Qt::Key_3)}},
        {text("edit.arrow"), text("矢印を引く"), ImageEdit, {key(Qt::Key_4)}},
        {text("edit.blur"), text("ぼかす"), ImageEdit, {key(Qt::Key_5)}},
        {text("edit.mosaic"), text("モザイクをかける"), ImageEdit, {key(Qt::Key_6)}},
        {text("edit.remove"), text("選んだものを消す"), ImageEdit, {key(Qt::Key_Delete), key(Qt::Key_Backspace)}},
        {text("edit.compare"), text("押している間、出来上がりを見る"), ImageEdit, {key(Qt::Key_C, shift)}},
        {text("edit.brighter"), text("明るくする（編集）"), ImageEdit, {}},
        {text("edit.darker"), text("暗くする（編集）"), ImageEdit, {}},
        {text("edit.zoomIn"), text("拡大（編集）"), ImageEdit, {fromWheel(1, ctrl), fromWheel(1, 0), key(Qt::Key_Plus), key(Qt::Key_Plus, shift)}},
        {text("edit.zoomOut"), text("縮小（編集）"), ImageEdit, {fromWheel(-1, ctrl), fromWheel(-1, 0), key(Qt::Key_Minus)}},
        {text("edit.fit"), text("窓に合わせる（編集）"), ImageEdit, {key(Qt::Key_0)}},
        {text("edit.pan"), text("見る場所を動かす（編集）"), ImageEdit, {fromDrag(int(Qt::RightButton), 0), fromDrag(int(Qt::MiddleButton), 0)}},

        {text("playlist.play"), text("選んだ曲を鳴らす"), Music, {key(Qt::Key_Return), key(Qt::Key_Enter)}},
        {text("playlist.selectUp"), text("上の曲を選ぶ"), Music, {key(Qt::Key_Up)}},
        {text("playlist.selectDown"), text("下の曲を選ぶ"), Music, {key(Qt::Key_Down)}},
        {text("playlist.selectAll"), text("全部の曲を選ぶ"), Music, {key(Qt::Key_A, ctrl)}},
        {text("playlist.moveUp"), text("選んだ曲を上へ"), Music, {key(Qt::Key_Up, int(Qt::AltModifier))}},
        {text("playlist.moveDown"), text("選んだ曲を下へ"), Music, {key(Qt::Key_Down, int(Qt::AltModifier))}},
        {text("playlist.remove"), text("選んだ曲を外す"), Music, {key(Qt::Key_Delete)}},
        {text("playlist.findMissing"), text("見つからない曲を探す"), Music, {}},

        {text("video.toggle"), text("動画を再生 / 一時停止"), Video, {left}},
        {text("video.back"), text("戻る"), Video, {key(Qt::Key_Left)}},
        {text("video.forward"), text("進む"), Video, {key(Qt::Key_Right)}},
        {text("video.jumpBack"), text("全体の割合で戻る"), Video, {fromWheel(1, 0)}},
        {text("video.jumpForward"), text("全体の割合で進む"), Video, {fromWheel(-1, 0)}},
        {text("video.volumeUp"), text("音量を上げる（動画）"), Video, {fromWheel(1, shift)}},
        {text("video.volumeDown"), text("音量を下げる（動画）"), Video, {fromWheel(-1, shift)}},
        {text("video.restart"), text("最初から"), Video, {key(Qt::Key_Home)}},
        {text("video.nextSection"), text("次の区切り"), Video, {key(Qt::Key_PageDown, shift)}},
        {text("video.previousSection"), text("前の区切り"), Video, {key(Qt::Key_PageUp, shift)}},
        {text("video.sections"), text("区切りの一覧を出す / 隠す"), Video, {key(Qt::Key_G)}},
        {text("video.loopSection"), text("今の区切りを繰り返す / やめる"), Video, {key(Qt::Key_G, shift)}},
        {text("video.addSection"), text("今の位置に区切りを足す"), Video, {key(Qt::Key_G, ctrl)}},
        {text("video.loopPoints"), text("A-B を繰り返す（始め → 終わり → やめる）"), Video, {key(Qt::Key_I)}},
        {text("video.zoomIn"), text("拡大（動画）"), Video,
         {fromWheel(1, ctrl), key(Qt::Key_Plus), key(Qt::Key_Plus, shift)}},
        {text("video.zoomOut"), text("縮小（動画）"), Video, {fromWheel(-1, ctrl), key(Qt::Key_Minus)}},
        {text("video.fit"), text("窓に合わせる（動画）"), Video, {key(Qt::Key_0)}},
        {text("video.actual"), text("等倍（動画）"), Video, {key(Qt::Key_1)}},
        {text("video.pan"), text("見る場所を動かす（動画）"), Video, {fromDrag(int(Qt::LeftButton), 0)}},
        {text("video.enhance"), text("輪郭を整える / そのまま（動画）"), Video, {key(Qt::Key_Q)}},
        {text("video.rotateRight"), text("右に回転（動画）"), Video, {key(Qt::Key_R)}},
        {text("video.rotateLeft"), text("左に回転（動画）"), Video, {key(Qt::Key_R, shift)}},
        {text("video.flipH"), text("左右を反転（動画）"), Video, {key(Qt::Key_H, shift)}},
        {text("video.flipV"), text("上下を反転（動画）"), Video, {key(Qt::Key_V, shift)}},
        {text("video.tracks"), text("字幕と音声の設定を出す / 隠す"), Video, {key(Qt::Key_T)}},
        {text("video.nextSubtitle"), text("次の字幕"), Video, {key(Qt::Key_V)}},
        {text("video.nextAudio"), text("次の音声"), Video, {key(Qt::Key_B)}},
        {text("video.subtitleEarlier"), text("字幕を 0.1 秒早く"), Video, {key(Qt::Key_Z)}},
        {text("video.subtitleLater"), text("字幕を 0.1 秒遅く"), Video, {key(Qt::Key_X)}},
        {text("video.aspect"), text("縦横比を替える"), Video, {key(Qt::Key_A)}},
        {text("video.slower"), text("遅くする"), Video, {key(Qt::Key_BracketLeft)}},
        {text("video.faster"), text("速くする"), Video, {key(Qt::Key_BracketRight)}},
        {text("video.normalSpeed"), text("速さを戻す"), Video, {key(Qt::Key_Backspace)}},
        {text("video.nextFrame"), text("コマ送り"), Video, {key(Qt::Key_Period)}},
        {text("video.previousFrame"), text("コマ戻し"), Video, {key(Qt::Key_Comma)}},
        {text("video.discMenu"), text("ディスクのメニューへ"), Video, {key(Qt::Key_M)}},

        {text("lyrics.make"), text("歌詞に時刻を付ける"), Common, {key(Qt::Key_K, ctrl)}},
        {text("making.mark"), text("時刻を付ける"), LyricMaking, {key(Qt::Key_Space)}},
        {text("making.finish"), text("歌い終わりを付ける"), LyricMaking, {key(Qt::Key_Return), key(Qt::Key_Enter)}},
        {text("making.undo"), text("1 つ戻して、少し前から聴く"), LyricMaking, {key(Qt::Key_Backspace), key(Qt::Key_Z, ctrl)}},
        {text("making.toggle"), text("再生 / 一時停止（歌詞作り）"), LyricMaking, {key(Qt::Key_P)}},
        {text("making.back"), text("2 秒戻る"), LyricMaking, {key(Qt::Key_Left)}},
        {text("making.forward"), text("2 秒進む"), LyricMaking, {key(Qt::Key_Right)}},
        {text("making.up"), text("前の行へ"), LyricMaking, {key(Qt::Key_Up)}},
        {text("making.down"), text("次の行へ"), LyricMaking, {key(Qt::Key_Down)}},
        {text("making.earlier"), text("付けた時刻を 0.01 秒早く"), LyricMaking, {key(Qt::Key_BracketLeft)}},
        {text("making.later"), text("付けた時刻を 0.01 秒遅く"), LyricMaking, {key(Qt::Key_BracketRight)}},
        {text("making.muchEarlier"), text("付けた時刻を 0.1 秒早く"), LyricMaking, {key(Qt::Key_BraceLeft, shift), key(Qt::Key_BracketLeft, shift)}},
        {text("making.muchLater"), text("付けた時刻を 0.1 秒遅く"), LyricMaking, {key(Qt::Key_BraceRight, shift), key(Qt::Key_BracketRight, shift)}},
        {text("making.clear"), text("今の行の時刻を消す"), LyricMaking, {key(Qt::Key_Delete)}},
        {text("making.save"), text("歌詞を保存"), LyricMaking, {key(Qt::Key_S, ctrl)}},
        {text("making.close"), text("歌詞作りを終える"), LyricMaking, {key(Qt::Key_Escape)}},

        {text("disc.up"), text("メニュー: 上"), DiscMenu, {key(Qt::Key_Up)}},
        {text("disc.down"), text("メニュー: 下"), DiscMenu, {key(Qt::Key_Down)}},
        {text("disc.left"), text("メニュー: 左"), DiscMenu, {key(Qt::Key_Left)}},
        {text("disc.right"), text("メニュー: 右"), DiscMenu, {key(Qt::Key_Right)}},
        {text("disc.select"), text("メニュー: 決定"), DiscMenu,
         {key(Qt::Key_Return), key(Qt::Key_Enter), key(Qt::Key_Space)}},
        {text("disc.click"), text("メニュー: 指した所を決定"), DiscMenu, {left, leftTwice}},
        {text("disc.previous"), text("メニュー: 戻る"), DiscMenu, {key(Qt::Key_Backspace)}},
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

QString Actions::lookup(int context, const QString &input) const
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
    return inputs(id) == original(id).inputs;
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
            text += QString(word).chopped(1) + QStringLiteral(" + ");
            rest.remove(0, word.size());
        }
    }
    for (const auto &[name, label] : names) {
        if (rest == name)
            return text + label;
    }
    return text + rest;
}

QString Actions::scene(const QString &id) const
{
    const Action *action = find(id);
    switch (action ? action->context : Common) {
    case Video:
        return tr("動画");
    case Image:
        return tr("画像");
    case ImageEdit:
        return tr("画像の編集");
    case Music:
        return tr("プレイリスト");
    case LyricMaking:
        return tr("歌詞作り");
    case DiscMenu:
        return tr("ディスクのメニュー");
    case Common:
        break;
    }
    return tr("いつでも");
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
        for (const QString &input : wanted) {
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
