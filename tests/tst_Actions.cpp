#include "Actions.h"

#include <QSignalSpy>
#include <QTest>

namespace {

QString id(const char *name)
{
    return QString::fromLatin1(name);
}

} // namespace

class ActionsTest : public QObject
{
    Q_OBJECT

private slots:
    void inputNames()
    {
        QCOMPARE(Actions::fromKey(Qt::Key_T, int(Qt::ControlModifier)), id("Ctrl+T"));
        QCOMPARE(Actions::fromKey(Qt::Key_Space, int(Qt::KeypadModifier)), id("Space"));
        QCOMPARE(Actions::fromKey(Qt::Key_Backtab, 0), Actions::fromKey(Qt::Key_Tab, int(Qt::ShiftModifier)));
        QVERIFY(Actions::fromKey(Qt::Key_Shift, int(Qt::ShiftModifier)).isEmpty());
        QCOMPARE(Actions::fromMouse(Qt::BackButton, 0), id("MouseBack"));
        QCOMPARE(Actions::fromWheel(-120, int(Qt::ShiftModifier)), id("Shift+WheelDown"));
        QVERIFY(Actions::fromWheel(0, 0).isEmpty());
    }

    void sceneComesBeforeCommon()
    {
        const Actions actions;
        const QString up = Actions::fromKey(Qt::Key_Up, 0);
        QCOMPARE(actions.lookup(Actions::Video, up), id("volume.up"));
        QCOMPARE(actions.lookup(Actions::DiscMenu, up), id("disc.up"));
        QCOMPARE(actions.lookup(Actions::Image, Actions::fromKey(Qt::Key_F, 0)), id("window.fullscreen"));
        QCOMPARE(actions.lookup(Actions::Image, Actions::fromKey(Qt::Key_Left, 0)), id("image.previous"));
        QCOMPARE(actions.lookup(Actions::Video, Actions::fromWheel(-120, int(Qt::ShiftModifier))), id("video.back"));
        QVERIFY(actions.lookup(Actions::Music, Actions::fromKey(Qt::Key_Left, 0)).isEmpty());
    }

    void picturesOnly()
    {
        const Actions actions;
        const QString key = Actions::fromKey(Qt::Key_L, int(Qt::AltModifier));
        for (const auto scene : {Actions::Video, Actions::Image, Actions::Music})
            QCOMPARE(actions.lookup(scene, key), id("list.pictures"));
    }

    void turnsTheArrows()
    {
        QCOMPARE(Actions::turned(id("image.next"), id("Right")), id("image.previous"));
        QCOMPARE(Actions::turned(id("image.previousOne"), id("Shift+Left")), id("image.nextOne"));
        QCOMPARE(Actions::turned(id("image.next"), id("WheelDown")), id("image.next"));
        QCOMPARE(Actions::turned(id("video.back"), id("Left")), id("video.back"));
        QCOMPARE(Actions::turned(id("image.nextFrame"), id("Right")), id("image.nextFrame"));
    }

    void keysHeldWithTheMouse()
    {
        Actions actions;
        const QString both = id("Alt+Meta+{+WheelUp");
        QVERIFY(actions.bind(id("video.zoomIn"), both).isEmpty());
        const int mods = int(Qt::AltModifier | Qt::MetaModifier);
        const QString wheel = Actions::fromWheel(120, mods);
        QCOMPARE(actions.lookup(Actions::Video, wheel), id("video.fineForward"));
        QVERIFY(actions.leads(Actions::fromKey(Qt::Key_BraceLeft, mods)));
        QVERIFY(!actions.leads(Actions::fromKey(Qt::Key_BraceLeft, 0)));
        actions.hold(Qt::Key_BraceLeft);
        QCOMPARE(actions.holding(wheel), both);
        QVERIFY(!actions.heldUsed());
        QCOMPARE(actions.lookup(Actions::Video, wheel), id("video.zoomIn"));
        QVERIFY(actions.heldUsed());
        QCOMPARE(actions.lookup(Actions::Video, id("WheelUp")), id("video.jumpForward")); // 組み合わせが無ければ、いつものもの
        QCOMPARE(actions.lookup(Actions::Video, id("Space")), id("play.toggle"));
        QCOMPARE(Actions::describe(both), QStringLiteral("Alt + Win + { + ホイール上"));
        actions.hold(Qt::Key_Plus);
        QCOMPARE(Actions::describe(actions.holding(id("Ctrl+MouseLeft"))), QStringLiteral("Ctrl + + + 左クリック"));
        actions.hold(0);
        QCOMPARE(actions.lookup(Actions::Video, wheel), id("video.fineForward"));
    }

    void winDoesNotGetInTheWay()
    {
        Actions actions;
        QCOMPARE(actions.lookup(Actions::Video, id("Ctrl+Meta+WheelUp")), id("video.zoomIn")); // 動画の初めの割り当て
        QCOMPARE(actions.lookup(Actions::Video, id("Alt+Meta+WheelUp")), id("video.fineForward"));
        QCOMPARE(actions.lookup(Actions::Video, id("Meta+WheelUp")), id("video.jumpForward"));
        QCOMPARE(actions.lookup(Actions::Image, id("Ctrl+Meta+WheelUp")), id("image.zoomIn"));
        QCOMPARE(actions.lookup(Actions::Image, id("Alt+WheelDown")), id("image.zoomOut"));
        QCOMPARE(actions.lookup(Actions::Video, id("Ctrl+Shift+Meta+Right")), id("split.right"));
        QCOMPARE(actions.lookup(Actions::Video, id("Meta+Space")), id("play.toggle"));
        QVERIFY(actions.lookup(Actions::Video, id("Ctrl+Space")).isEmpty()); // 外して考えるのは Win だけ
        actions.bind(id("video.fineForward"), id("Meta+WheelUp")); // Win を付けて決めたものが先
        QCOMPARE(actions.lookup(Actions::Video, id("Meta+WheelUp")), id("video.fineForward"));
        QCOMPARE(actions.lookup(Actions::Video, id("WheelUp")), id("video.jumpForward"));
        QCOMPARE(actions.lookup(Actions::Video, id("Ctrl+WheelUp")), id("video.zoomIn"));
        QCOMPARE(actions.lookup(Actions::Video, id("Shift+WheelUp")), id("video.forward"));
        QCOMPARE(actions.lookup(Actions::Video, id("Right")), id("video.forward"));
        QCOMPARE(actions.lookup(Actions::Video, id("Ctrl+Alt+WheelDown")), id("video.volumeDown"));
        actions.bind(id("play.toggle"), id("Shift+K+WheelDown"));
        actions.hold(Qt::Key_K);
        QCOMPARE(actions.lookup(Actions::Video, id("Shift+Meta+WheelDown")), id("play.toggle"));
        QVERIFY(actions.leads(id("Shift+Meta+K")));
    }

    void plusIsOneKey()
    {
        // 日本語や英語のキーボードでは、+ は Shift を押して打つ
        QCOMPARE(Actions::fromKey(Qt::Key_Plus, int(Qt::ShiftModifier)), id("+"));
        QCOMPARE(Actions::fromKey(Qt::Key_Plus, int(Qt::ControlModifier | Qt::ShiftModifier)), id("Ctrl++"));
        Actions actions;
        for (const int scene : {int(Actions::Video), int(Actions::Image), int(Actions::ImageEdit)})
            QVERIFY(!actions.lookup(scene, Actions::fromKey(Qt::Key_Plus, int(Qt::ShiftModifier))).isEmpty());
        // 前の版で保存したもの
        actions.applyChanges({{id("image.zoomIn"), QStringList{id("+"), id("Shift++"), id("Alt+WheelUp")}}});
        QCOMPARE(actions.inputs(id("image.zoomIn")), (QStringList{id("+"), id("Alt+WheelUp")}));
        // 順番だけの違いは、変えたことにしない
        actions.applyChanges({{id("image.zoomIn"), QStringList{id("+"), id("Alt+WheelUp"), id("Ctrl+WheelUp")}}});
        QVERIFY(actions.isDefault(id("image.zoomIn")));
        QVERIFY(actions.changes().isEmpty());
    }

    void shelves()
    {
        Actions actions;
        QCOMPARE(actions.shelf(id("video.back")), Actions::Video);
        QCOMPARE(actions.shelf(id("disc.up")), Actions::Video);
        QCOMPARE(actions.shelf(id("music.next")), Actions::Music);
        QCOMPARE(actions.shelf(id("making.mark")), Actions::Music);
        QCOMPARE(actions.shelf(id("image.batch")), Actions::Image);
        QCOMPARE(actions.shelf(id("edit.crop")), Actions::Image);
        QCOMPARE(actions.shelf(id("play.toggle")), Actions::Common);
    }

    void defaultsDoNotCollide()
    {
        const Actions actions;
        for (const QString &name : actions.ids()) {
            QVERIFY2(!actions.label(name).isEmpty(), qPrintable(name));
            Actions copy;
            for (const QString &input : actions.inputs(name)) {
                copy.unbind(name, input);
                QCOMPARE(copy.bind(name, input), QStringList());
            }
        }
    }

    void collisionsAreReportedThenReplaced()
    {
        Actions actions;
        QSignalSpy changed(&actions, &Actions::bindingsChanged);
        const QString space = Actions::fromKey(Qt::Key_Space, 0);
        QCOMPARE(actions.bind(id("window.fullscreen"), space), QStringList{id("play.toggle")});
        QCOMPARE(changed.count(), 0);
        QCOMPARE(actions.lookup(Actions::Video, space), id("play.toggle"));

        QCOMPARE(actions.bind(id("window.fullscreen"), space, true), QStringList());
        QCOMPARE(actions.lookup(Actions::Video, space), id("window.fullscreen"));
        QVERIFY(!actions.inputs(id("play.toggle")).contains(space));

        actions.resetToDefaults();
        QCOMPARE(actions.lookup(Actions::Video, space), id("play.toggle"));
    }

    void changesComeBack()
    {
        Actions actions;
        QVERIFY(actions.changes().isEmpty());
        actions.bind(id("music.next"), id("PgDown"), true); // 次のファイル から取る
        actions.unbind(id("window.fullscreen"), id("F"));
        QCOMPARE(actions.changes().size(), 3);

        Actions other;
        other.applyChanges(actions.changes());
        QCOMPARE(other.lookup(Actions::Common, id("PgDown")), id("music.next"));
        QVERIFY(other.lookup(Actions::Common, id("F")).isEmpty());
        QCOMPARE(other.changes(), actions.changes());

        // 自分で決めたものが、最初の割り当てに勝つ
        other.applyChanges({{id("music.next"), QStringList{id("Space")}}, {id("いつか消えた操作"), QStringList{id("X")}}});
        QCOMPARE(other.lookup(Actions::Common, id("Space")), id("music.next"));
        QVERIFY(other.inputs(id("play.toggle")).isEmpty());
    }

    void oneActionGoesBack()
    {
        Actions actions;
        actions.bind(id("music.next"), id("PgDown"), true);
        QCOMPARE(actions.reset(id("file.next")), QStringList{id("music.next")});
        QCOMPARE(actions.reset(id("file.next"), true), QStringList());
        QVERIFY(actions.isDefault(id("file.next")));
        QVERIFY(actions.isDefault(id("music.next")));
        QVERIFY(actions.changes().isEmpty());
    }

    void words()
    {
        QCOMPARE(Actions::describe(id("Ctrl+Shift+T")), id("Ctrl + Shift + T"));
        QCOMPARE(Actions::describe(id("Ctrl++")), id("Ctrl + +"));
        QCOMPARE(Actions::describe(id("Alt+MouseLeftDouble")), QStringLiteral("Alt + 左ダブルクリック"));
        const Actions actions;
        QCOMPARE(actions.hiddenBy(id("volume.up"), id("Up")), (QStringList{id("playlist.selectUp"), id("making.up"), id("disc.up")}));
    }

    void rightClickOpensTheMenu()
    {
        const Actions actions;
        const QString right = Actions::fromMouse(Qt::RightButton, 0);
        for (const auto scene : {Actions::Video, Actions::Image, Actions::ImageEdit, Actions::Song, Actions::Common, Actions::DiscMenu})
            QCOMPARE(actions.lookup(scene, right), id("view.menu"));
        // 右ドラッグは、編集中の絵を動かすまま
        QCOMPARE(actions.lookup(Actions::ImageEdit, Actions::fromDrag(Qt::RightButton, 0)), id("edit.pan"));
    }

    void addKeyIsFree()
    {
        const Actions actions;
        const QString key = Actions::fromKey(Qt::Key_A, int(Qt::ControlModifier | Qt::ShiftModifier));
        for (const auto scene : {Actions::Video, Actions::Image, Actions::Music, Actions::Song, Actions::Common})
            QCOMPARE(actions.lookup(scene, key), id("playlist.addNow"));
    }

    void mouseCanDoAnything()
    {
        Actions actions;
        const QString back = Actions::fromMouse(Qt::BackButton, 0);
        QCOMPARE(actions.bind(id("video.back"), back), QStringList());
        QCOMPARE(actions.lookup(Actions::Video, back), id("video.back"));
    }
};

QTEST_GUILESS_MAIN(ActionsTest)
#include "tst_Actions.moc"
