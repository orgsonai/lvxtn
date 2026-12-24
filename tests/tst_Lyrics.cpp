#include "Lyrics.h"

#include <QTest>

class LyricsTest : public QObject
{
    Q_OBJECT

private slots:
    void plainText()
    {
        const Lyrics l = Lyrics::parse(QStringLiteral("一行目\n\n二行目\n\n"));
        QVERIFY(!l.timed());
        QCOMPARE(l.lines.size(), 3);
        QCOMPARE(l.lines[2].text(), QStringLiteral("二行目"));
        QCOMPARE(l.lineAt(1000), -1);
    }

    void lineTimes()
    {
        const Lyrics l = Lyrics::parse(QStringLiteral("[ti:朝]\r\n[00:12.5]窓を開けたら\r\n[00:17.25]鳥が鳴いていた\r\n"));
        QCOMPARE(l.lines.size(), 2);
        QCOMPARE(l.lines[0].start, 12500);
        QCOMPARE(l.lines[1].start, 17250);
        QCOMPARE(l.lineAt(12499), -1);
        QCOMPARE(l.lineAt(12500), 0);
        QCOMPARE(l.lineAt(99999), 1);
        // 文字ごとの時刻が無ければ、割り振らずに行全体
        QCOMPARE(l.sungCharacters(0, 12600), 6.0);
    }

    void repeatedLinesAndOffset()
    {
        const Lyrics l = Lyrics::parse(QStringLiteral("[offset:500]\n[00:10.00][00:20.00]らら\n[00:15.00]るる\n"));
        QCOMPARE(l.lines.size(), 3);
        QCOMPARE(l.lines[0].start, 9500);
        QCOMPARE(l.lines[1].text(), QStringLiteral("るる"));
        QCOMPARE(l.lines[2].start, 19500);
    }

    void karaoke()
    {
        const Lyrics l = Lyrics::parse(QStringLiteral("[00:10.00]<00:10.00>夜<00:10.40>明け<00:11.40>\n"));
        QCOMPARE(l.lines.size(), 1);
        QCOMPARE(l.lines[0].parts.size(), 2);
        QCOMPARE(l.lines[0].end, 11400);
        QCOMPARE(l.sungCharacters(0, 9999), 0.0);
        QCOMPARE(l.sungCharacters(0, 10200), 0.5);
        QCOMPARE(l.sungCharacters(0, 10900), 2.0); // 夜 + 「明け」の半分
        QCOMPARE(l.sungCharacters(0, 20000), 3.0);
    }

    void saves()
    {
        const QString source = QStringLiteral("[00:10.00]<00:10.00>夜<00:10.40>明け<00:11.40>\n[01:02.03]<01:02.03>朝\n");
        const Lyrics l = Lyrics::parse(source);
        QCOMPARE(l.toLrc(), source);
        QCOMPARE(Lyrics::parse(l.toLrc()).lines, l.lines);
        QCOMPARE(l.toLrc(false), QStringLiteral("[00:10.00]夜明け\n[01:02.03]朝\n"));
    }

    void names()
    {
        const QStringList names = Lyrics::candidateNames(QStringLiteral("/音楽/01. 朝.flac"));
        QCOMPARE(names.first(), QStringLiteral("01. 朝.lrc"));
        QVERIFY(names.contains(QStringLiteral("01. 朝.txt")));
        QVERIFY(names.contains(QStringLiteral("01. 朝.flac.lrc")));
    }
};

QTEST_APPLESS_MAIN(LyricsTest)
#include "tst_Lyrics.moc"
