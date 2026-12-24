#include "ReadAhead.h"

#include <QTest>

using namespace ReadAhead;
using L = QList<int>;

class ReadAheadTest : public QObject
{
    Q_OBJECT

    const QList<qint64> m_ten = QList<qint64>(10, 33);

private slots:
    void directionComesFirst()
    {
        Settings s{Scope::Range, 3, 1, 0};
        QCOMPARE(plan(4, 1, m_ten, {}, s).wanted, (L{4, 5, 6, 7, 3}));
        QCOMPARE(plan(4, -1, m_ten, {}, s).wanted, (L{4, 3, 2, 1, 5}));
        QCOMPARE(plan(9, 1, m_ten, {}, s).wanted, (L{9, 8}));
    }

    void whicheverLimitComesFirst()
    {
        QCOMPARE(plan(4, 1, m_ten, {}, {Scope::Both, 5, 2, 100}).wanted, (L{4, 5, 6}));
        QCOMPARE(plan(4, 1, m_ten, {}, {Scope::Both, 1, 1, 1000}).wanted, (L{4, 5, 3}));
    }

    void memoryOnly()
    {
        QCOMPARE(plan(4, 1, m_ten, {}, {Scope::Memory, 0, 0, 33 * 5}).wanted, (L{4, 5, 6, 3, 7}));
        QCOMPARE(plan(4, 1, m_ten, {}, {Scope::Memory, 0, 0, 100000}).wanted.size(), 10);
    }

    void currentIsAlwaysMade()
    {
        QCOMPARE(plan(4, 1, m_ten, {}, {Scope::Both, 5, 2, 1}).wanted, (L{4}));
    }

    void bigImagesAreSkippedAndOldOnesDropped()
    {
        QList<qint64> sizes = m_ten;
        sizes[5] = 0; // 元から十分大きい
        const Plan p = plan(4, 1, sizes, {0, 4, 6}, {Scope::Range, 2, 0, 0});
        QCOMPARE(p.wanted, (L{4, 6}));
        QCOMPARE(p.evict, (L{0}));
    }
};

QTEST_APPLESS_MAIN(ReadAheadTest)
#include "tst_ReadAhead.moc"
