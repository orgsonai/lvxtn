#include "Sections.h"

#include <QTest>

#include <limits>

class SectionsTest : public QObject
{
    Q_OBJECT

    const QList<Section> three{{0, QStringLiteral("はじまり")}, {15, QStringLiteral("港")}, {32.5, {}}};

private slots:
    void sortsAndDropsUnusable()
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        QCOMPARE(Sections::tidy({three[2], {nan, {}}, three[0], {-1, {}}, three[1]}), three);
        QVERIFY(Sections::tidy({{0, QStringLiteral("全部")}}).isEmpty());
        QCOMPARE(Sections::tidy({{20, {}}}).size(), 1); // 途中に 1 つなら、意味がある
    }

    void knowsWhereItIs()
    {
        QCOMPARE(Sections::at(three, 0), 0);
        QCOMPARE(Sections::at(three, 14.8), 0);
        QCOMPARE(Sections::at(three, 14.96), 1); // 頭へ飛んだ時の、1 コマ手前
        QCOMPARE(Sections::at(three, 59), 2);
        QCOMPARE(Sections::at({{20, {}}}, 5), -1);
        QCOMPARE(Sections::at({}, 5), -1);
    }

    void ends()
    {
        QCOMPARE(Sections::end(three, 0, 60), 15.0);
        QCOMPARE(Sections::end(three, 2, 60), 60.0);
    }

    void adds()
    {
        QList<Section> list;
        QCOMPARE(Sections::add(list, 0.2), 0); // 頭そのものに足した
        list.clear();
        QCOMPARE(Sections::add(list, 20), 1);
        QCOMPARE(list.first().start, 0.0);
        QCOMPARE(Sections::add(list, 20.3), -1);
        QCOMPARE(Sections::add(list, 19.7), -1);
        QCOMPARE(Sections::add(list, 10), 1);
        QCOMPARE(Sections::add(list, 30), 3);
        QCOMPARE(list.size(), 4);
    }

    void next()
    {
        QCOMPARE(Sections::step(three, 0, 1), 1);
        QCOMPARE(Sections::step(three, 14.96, 1), 2); // 同じ所で足踏みしない
        QCOMPARE(Sections::step(three, 40, 1), -1);   // 最後では、終わらせずにそのまま
        QCOMPARE(Sections::step({{20, {}}}, 5, 1), 0);
        QCOMPARE(Sections::step({}, 5, 1), -1);
    }

    void previous()
    {
        QCOMPARE(Sections::step(three, 40, -1), 2);
        QCOMPARE(Sections::step(three, 34, -1), 1); // 頭のすぐ後なら、1 つ前へ
        QCOMPARE(Sections::step(three, 10, -1), 0);
        QCOMPARE(Sections::step(three, 1, -1), -1);
        QCOMPARE(Sections::step({{20, {}}}, 5, -1), -1);
    }
};

QTEST_GUILESS_MAIN(SectionsTest)
#include "tst_Sections.moc"
