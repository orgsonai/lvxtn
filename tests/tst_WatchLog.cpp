#include "WatchLog.h"

#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

class WatchLogTest : public QObject
{
    Q_OBJECT

private slots:
    void remembersTheMiddle()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("深い/watched.json"));
        const QString a = QStringLiteral("/a.mp4");
        {
            WatchLog log(file);
            log.note(a, 5, 1000); // 見始めたばかり
            QCOMPARE(log.at(a), 0.0);
            log.note(a, 400, 1000);
            log.note(QStringLiteral("/短い.mp4"), 30, 50);
            QCOMPARE(log.at(QStringLiteral("/短い.mp4")), 0.0);
        }
        WatchLog log(file);
        QCOMPARE(log.at(a), 400.0);
        log.note(a, 969, 1000);
        QCOMPARE(log.at(a), 969.0);
        log.note(a, 970, 1000); // 残り 3% は見終わり
        QCOMPARE(log.at(a), 0.0);
        log.note(a, 7000, 7200); // 長い動画でも、残り 3 分まで
        QCOMPARE(log.at(a), 7000.0);
        log.clear();
        QCOMPARE(log.at(a), 0.0);
        QVERIFY(!QFileInfo::exists(file));
    }

    void twoAppsKeepBoth()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("w.json"));
        WatchLog one(file), two(file);
        one.note(QStringLiteral("/a.mp4"), 100, 1000);
        two.note(QStringLiteral("/b.mp4"), 200, 1000);
        one.note(QStringLiteral("/a.mp4"), 110, 1000);
        QCOMPARE(two.at(QStringLiteral("/a.mp4")), 110.0);
        QCOMPARE(one.at(QStringLiteral("/b.mp4")), 200.0);
    }

    void forgetsTheOldest()
    {
        QTemporaryDir dir;
        WatchLog log(dir.filePath(QStringLiteral("w.json")));
        for (int i = 0; i < 501; ++i)
            log.note(QStringLiteral("/%1").arg(i), 100, 1000);
        int kept = 0;
        for (int i = 0; i < 501; ++i)
            kept += log.at(QStringLiteral("/%1").arg(i)) > 0;
        QCOMPARE(kept, 500);
        QCOMPARE(log.at(QStringLiteral("/500")), 100.0);
    }
};

QTEST_APPLESS_MAIN(WatchLogTest)
#include "tst_WatchLog.moc"
