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
        QCOMPARE(actions.lookup(Actions::Video, Actions::fromKey(Qt::Key_Left, 0)), id("video.back"));
        QVERIFY(actions.lookup(Actions::Music, Actions::fromKey(Qt::Key_Left, 0)).isEmpty());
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
