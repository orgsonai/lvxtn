#include "Leveler.h"
#include "MediaInfo.h"
#include "TrackCache.h"

#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class LevelerTest : public QObject
{
    Q_OBJECT

    static bool tone(const QString &path, double decibels, int seconds)
    {
        return QProcess::execute(QStringLiteral("ffmpeg"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
            QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=1000:r=8000:d=%1").arg(seconds), QStringLiteral("-af"),
            QStringLiteral("volume=%1dB").arg(decibels), path}) == 0;
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg が無い");
    }

    void bringsFilesToTheSameLevel()
    {
        QTemporaryDir dir;
        const QString loud = dir.filePath(QStringLiteral("大きい.wav"));
        const QString quiet = dir.filePath(QStringLiteral("小さい.wav"));
        const QString silent = dir.filePath(QStringLiteral("無音.wav"));
        QVERIFY(tone(loud, 10, 4) && tone(quiet, -8, 4) && tone(silent, -200, 4));
        TrackCache cache{QString()};
        Leveler levels(&cache);
        QCOMPARE(levels.gain(loud), 0.0); // 切なら動かさず、測りもしない
        QCOMPARE(levels.seen(loud).value(QStringLiteral("state")).toString(), QStringLiteral("none"));

        levels.set(true, -16);
        QSignalSpy done(&levels, &Leveler::changed);
        QCOMPARE(levels.gain(loud), 0.0);
        QCOMPARE(levels.seen(loud).value(QStringLiteral("state")).toString(), QStringLiteral("measuring"));
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 15000);
        const double down = levels.gain(loud);
        const double lufs = levels.seen(loud).value(QStringLiteral("lufs")).toDouble();
        QVERIFY(std::abs(lufs + down + 16) < 0.01);
        QVERIFY(down < 0);

        QCOMPARE(levels.gain(quiet), down); // 測れるまでは、前のものと同じだけ下げておく
        levels.gain(silent);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 3, 15000);
        QVERIFY(std::abs(levels.gain(quiet) - down - 18) < 0.2); // もとの差は 18 dB
        QCOMPARE(levels.gain(silent), 0.0);

        levels.set(true, -20);
        QVERIFY(std::abs(levels.gain(loud) - down + 4) < 0.01);
    }

    void leavesWhatItCannotMeasure()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("こわれた.mp3")));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("abc") == 3);
        file.close();
        TrackCache cache{QString()};
        Leveler levels(&cache);
        levels.set(true, -16);
        QSignalSpy done(&levels, &Leveler::changed);
        levels.gain(file.fileName());
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 15000);
        QCOMPARE(levels.gain(file.fileName()), 0.0);
        QCOMPARE(levels.gain(QStringLiteral("https://example.com/a.mp3")), 0.0);
        QCOMPARE(levels.seen(QStringLiteral("https://example.com/a.mp3")).value(QStringLiteral("state")).toString(), QStringLiteral("none"));
    }

    void longFilesAreSampled()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("長い.wav"));
        QVERIFY(tone(path, 0, 660));
        TrackCache cache{QString()};
        Leveler levels(&cache);
        levels.set(true, -16);
        QSignalSpy done(&levels, &Leveler::changed);
        levels.gain(path);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 20000);
        QVERIFY(!cache.loudness(path)); // 全体を測ったものとは分けて覚える
        QProcess whole;
        whole.start(QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(path));
        QVERIFY(whole.waitForFinished(30000));
        const auto exact = MediaInfo::parseLoudness(whole.readAllStandardError());
        QVERIFY(exact);
        QVERIFY(std::abs(levels.seen(path).value(QStringLiteral("lufs")).toDouble() - exact->lufs) < 0.3);
    }
};

QTEST_GUILESS_MAIN(LevelerTest)
#include "tst_Leveler.moc"
