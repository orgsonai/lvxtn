#include "Equalizer.h"
#include "Preferences.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QSettings>

class EqualizerTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("lvxtn-test"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_Equalizer"));
    }
    void init() { QSettings().clear(); }
    void cleanupTestCase() { QSettings().clear(); }

    void response()
    {
        QList<double> gains(10, 0);
        QCOMPARE(Equalizer::response(gains, 1000), 0);
        QCOMPARE(Equalizer::headroomFor(gains), 0);
        gains[5] = 6;
        QVERIFY(std::abs(Equalizer::response(gains, 1000) - 6) < 0.01); // 真ん中は、決めた量そのもの
        QVERIFY(Equalizer::response(gains, 100) < 0.2);
        QVERIFY(std::abs(Equalizer::headroomFor(gains) + 6) <= 0.1);
        gains[6] = 6; // 隣と重なる分も見込む
        QVERIFY(Equalizer::headroomFor(gains) < -7);
        QCOMPARE(Equalizer::headroomFor(QList<double>(10, -6)), 0); // 下げるだけなら、割れない
    }

    void remembers()
    {
        {
            Preferences preferences;
            Equalizer equalizer(&preferences);
            QVERIFY(!equalizer.on());
            QCOMPARE(equalizer.preset(), QStringLiteral("flat"));
            QSignalSpy changed(&equalizer, &Equalizer::changed);
            equalizer.setOn(true);
            equalizer.use(QStringLiteral("bass"));
            QCOMPARE(changed.count(), 2);
            QCOMPARE(equalizer.preset(), QStringLiteral("bass"));
            equalizer.setGain(9, 99);
            equalizer.setGain(10, 3);
            QCOMPARE(equalizer.gains().last(), 12);
            QCOMPARE(equalizer.preset(), QString());
        }
        Preferences preferences;
        Equalizer equalizer(&preferences);
        QVERIFY(equalizer.on());
        QCOMPARE(equalizer.gains().first(), 5);
        QCOMPARE(equalizer.gains().last(), 12);
        preferences.set(QStringLiteral("eq.gains"), QStringLiteral("3,abc,nan,-99"));
        QCOMPARE(equalizer.gains(), (QList<double>{3, 0, 0, -12, 0, 0, 0, 0, 0, 0}));
    }
};

QTEST_GUILESS_MAIN(EqualizerTest)
#include "tst_Equalizer.moc"
