#include "Shuffle.h"

#include <QTest>

class ShuffleTest : public QObject
{
    Q_OBJECT

    static QStringList keys(int count)
    {
        QStringList result;
        for (int i = 0; i < count; ++i)
            result << QString::number(i);
        return result;
    }

private slots:
    void everySongOnce()
    {
        const QStringList all = keys(50);
        Shuffle shuffle;
        shuffle.start(all[7]);
        QStringList heard{all[7]};
        for (QString key = shuffle.step(all, 1); !key.isEmpty(); key = shuffle.step(all, 1))
            heard << key;
        QCOMPARE(heard.size(), all.size());
        QVERIFY(heard != all);
        QStringList back;
        for (QString key = shuffle.step(all, -1); !key.isEmpty(); key = shuffle.step(all, -1))
            back.prepend(key);
        QCOMPARE(back, heard.first(49));
    }

    void removedAndAddedSongs()
    {
        const QString a = QStringLiteral("a"), b = QStringLiteral("b"), c = QStringLiteral("c");
        Shuffle shuffle;
        shuffle.start(a);
        QCOMPARE(shuffle.step({a, b}, 1), b);
        QCOMPARE(shuffle.step({a, c}, -1), a); // 今の b が外された
        QCOMPARE(shuffle.step({a, c}, 1), c);
        QCOMPARE(shuffle.step({a}, 1), QString());
        QCOMPARE(shuffle.step({}, -1), QString());
        QCOMPARE(shuffle.step({b}, 1), b);
    }

    void peekKeepsItsPromise()
    {
        const QStringList all = keys(20);
        Shuffle shuffle;
        shuffle.start(all[0]);
        for (QString next = shuffle.peek(all); !next.isEmpty(); next = shuffle.peek(all)) {
            QCOMPARE(shuffle.peek(all), next);
            QCOMPARE(shuffle.step(all, 1), next);
        }
        QCOMPARE(shuffle.step(all, 1), QString());
    }

    void nothingPlaying()
    {
        Shuffle shuffle;
        QCOMPARE(shuffle.step({}, 1), QString());
        QCOMPARE(shuffle.step({}, -1), QString());
        QCOMPARE(shuffle.step({QStringLiteral("a")}, 1), QStringLiteral("a"));
    }
};

QTEST_APPLESS_MAIN(ShuffleTest)
#include "tst_Shuffle.moc"
