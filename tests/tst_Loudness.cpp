#include "Loudness.h"

#include <QTest>

#include <limits>

using namespace Loudness;

class LoudnessTest : public QObject
{
    Q_OBJECT

private slots:
    // 設計書 §2 の例
    void average()
    {
        const Plan p = plan({{-8, -10}, {-14, -12}, {-20, -12}});
        QCOMPARE(p.target, -14.0);
        QCOMPARE(p.gains, (QList<double>{-6, 0, 6}));
    }

    void everythingIsLoweredToAvoidClipping()
    {
        const Plan p = plan({{-8, -10}, {-14, -12}, {-20, -4}});
        QCOMPARE(p.lowered, 3.0);
        QCOMPARE(p.target, -17.0);
        QCOMPARE(p.gains, (QList<double>{-9, -3, 3}));
    }

    // もともと上限を超えている曲のために、ほかの曲まで下げない
    void loudTrackDoesNotDragOthers()
    {
        const Plan p = plan({{-8, 0.5}, {-14, -12}, {-20, -12}});
        QCOMPARE(p.lowered, 0.0);
    }

    void fixedTarget()
    {
        Options o;
        o.target = -18;
        QCOMPARE(plan({{-10, -3}, {-20, -12}}, o).gains, (QList<double>{-8, 2}));
    }

    void albumsKeepTheirInnerDifference()
    {
        Options o;
        o.keepAlbums = true;
        o.target = -16;
        const Plan p = plan({{-12, -9, 1}, {-16, -12, 1}, {-20, -12, -1}}, o);
        QCOMPARE(p.gains, (QList<double>{-2, -2, 4}));
    }

    void silenceIsLeftAlone()
    {
        const double silent = -std::numeric_limits<double>::infinity();
        const Plan p = plan({{-10, -6}, {silent, silent}, {-14, -8}});
        QCOMPARE(p.target, -12.0);
        QCOMPARE(p.gains[1], 0.0);
        QVERIFY(plan({}).gains.isEmpty());
    }
};

QTEST_APPLESS_MAIN(LoudnessTest)
#include "tst_Loudness.moc"
