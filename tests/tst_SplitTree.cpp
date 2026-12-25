#include "SplitTree.h"

#include <QTest>

class SplitTreeTest : public QObject
{
    Q_OBJECT

private slots:
    void splitsAgainAndAgain()
    {
        SplitTree t(1);
        QCOMPARE(t.area(1), QRectF(0, 0, 1, 1));
        t.put(1, 2, SplitTree::Right);
        t.put(2, 3, SplitTree::Below);
        t.put(1, 4, SplitTree::Left);
        QCOMPARE(t.tabs(), (QList<int>{4, 1, 2, 3}));
        QCOMPARE(t.area(4), QRectF(0, 0, 0.25, 1));
        QCOMPARE(t.area(1), QRectF(0.25, 0, 0.25, 1));
        QCOMPARE(t.area(2), QRectF(0.5, 0, 0.5, 0.5));
        QCOMPARE(t.area(3), QRectF(0.5, 0.5, 0.5, 0.5));
        t.put(1, 3, SplitTree::Left); // もう入っている
        t.put(9, 5, SplitTree::Left); // 相手がいない
        QCOMPARE(t.tabs().size(), 4);
    }

    void restFillsTheGap()
    {
        SplitTree t(1);
        t.put(1, 2, SplitTree::Right);
        t.put(2, 3, SplitTree::Below);
        QCOMPARE(t.next(1), 2);
        QCOMPARE(t.next(3), 2);
        t.remove(1);
        QCOMPARE(t.area(2), QRectF(0, 0, 1, 0.5));
        t.remove(2);
        QCOMPARE(t.area(3), QRectF(0, 0, 1, 1));
        QCOMPARE(t.next(3), 0);
        t.remove(3);
        QVERIFY(t.tabs().isEmpty());
    }

    void linesMove()
    {
        SplitTree t(1);
        t.put(1, 2, SplitTree::Right);
        t.put(1, 3, SplitTree::Below);
        const QList<SplitTree::Line> lines = t.lines();
        QCOMPARE(lines.size(), 2);
        QVERIFY(!lines[0].down && lines[1].down);
        QCOMPARE(lines[1].area, QRectF(0, 0, 0.5, 1));
        t.setPart(0, 0.75);
        t.setPart(1, 0); // つぶれない
        QCOMPARE(t.area(3), QRectF(0, 0.1, 0.75, 0.9));
        QVERIFY(t.turn(2));
        QCOMPARE(t.area(2), QRectF(0, 0.75, 1, 0.25));
    }

    void looksToward()
    {
        SplitTree t(1); // 1 | 2 の下に 3
        t.put(1, 2, SplitTree::Right);
        t.put(2, 3, SplitTree::Below);
        t.setPart(1, 0.3);
        QCOMPARE(t.toward(1, SplitTree::Right), 3); // 長く接している方
        QCOMPARE(t.toward(2, SplitTree::Below), 3);
        QCOMPARE(t.toward(3, SplitTree::Left), 1);
        QCOMPARE(t.toward(1, SplitTree::Left), 0);
        QCOMPARE(t.toward(2, SplitTree::Above), 0);
    }

    void comesBackFromJson()
    {
        SplitTree t(11);
        t.put(11, 12, SplitTree::Right);
        t.put(12, 13, SplitTree::Below);
        t.setPart(0, 0.4);
        const QJsonValue json = t.toJson([](int id) { return id - 11; });
        const SplitTree same = SplitTree::fromJson(json, [](int row) { return row + 21; });
        QCOMPARE(same.tabs(), (QList<int>{21, 22, 23}));
        QCOMPARE(same.area(23), QRectF(0.4, 0.5, 0.6, 0.5));
        // 1 つ無くなっていれば、残りで埋める
        const SplitTree less = SplitTree::fromJson(json, [](int row) { return row == 1 ? 0 : row + 21; });
        QCOMPARE(less.tabs(), (QList<int>{21, 23}));
        QCOMPARE(less.area(23), QRectF(0.4, 0, 0.6, 1));
        QVERIFY(SplitTree::fromJson(QStringLiteral("x"), [](int row) { return row; }).tabs().isEmpty());
    }
};

QTEST_GUILESS_MAIN(SplitTreeTest)
#include "tst_SplitTree.moc"
