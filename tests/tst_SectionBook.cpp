#include "SectionBook.h"
#include "SectionSearch.h"

#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class SectionBookTest : public QObject
{
    Q_OBJECT

    static QList<double> starts(const QList<Section> &sections)
    {
        QList<double> result;
        for (const Section &section : sections)
            result << section.start;
        return result;
    }

private slots:
    void picksWhereSignsMeet()
    {
        const QByteArray log = "silence_start: 19.8\n"
                               "lavfi.scd.score: 29.3, lavfi.scd.time: 20\n"
                               "silence_end: 21.2 | silence_duration: 1.4\n"
                               "black_start:20 black_end:21 black_duration:1\n"
                               "lavfi.scd.score: 42.6, lavfi.scd.time: 21\n"
                               "silence_start: 39.5\nsilence_end: 40.5 | silence_duration: 1\n"
                               "lavfi.scd.score: 17.7, lavfi.scd.time: 40\n"
                               "lavfi.scd.score: 15.2, lavfi.scd.time: 50\n"  // 音が続いているので選ばない
                               "black_start:30 black_end:31 black_duration:1\n"; // これも
        QCOMPARE(starts(SectionSearch::parse(log, 70, true)), (QList<double>{0, 21, 40}));
        // 音の無い動画では、暗転だけで決める
        QCOMPARE(starts(SectionSearch::parse("black_start:30 black_end:31 black_duration:1\n", 60, false)),
                 (QList<double>{0, 31}));
        QVERIFY(SectionSearch::parse("lavfi.scd.score: 15.2, lavfi.scd.time: 50\n", 70, true).isEmpty());
        QVERIFY(SectionSearch::parse({}, 70, true).isEmpty());
    }

    void keepsThemApart()
    {
        // 1 時間の動画では 2 分あける。近い 2 つは、暗転の方を残す
        const QByteArray log = "silence_start: 600\nsilence_end: 603 | silence_duration: 3\n"
                               "lavfi.scd.score: 20, lavfi.scd.time: 601\n"
                               "silence_start: 650\nsilence_end: 652 | silence_duration: 2\n"
                               "black_start:650 black_end:651 black_duration:1\n"
                               "silence_start: 3590\n"
                               "black_start:3591 black_end:3600 black_duration:9\n"; // 最後の暗転は区切りではない
        QCOMPARE(starts(SectionSearch::parse(log, 3600, true)), (QList<double>{0, 651}));
    }

    void readsProgress()
    {
        QCOMPARE(SectionSearch::progress("out_time_us=1000000\nx=1\nout_time_us=2500000\nprogress=continue\n"), 2.5);
        QCOMPARE(SectionSearch::progress("out_time_us=N/A\n"), -1.0);
        QCOMPARE(SectionSearch::progress(""), -1.0);
    }

    void ownWinsAndCanBeForgotten()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("深い/sections.json"));
        const QString path = QStringLiteral("/動画.mp4");
        const QVariantList rows{QVariantMap{{QStringLiteral("start"), 12.5}, {QStringLiteral("title"), QStringLiteral("港")}}};
        {
            SectionBook book(file);
            QCOMPARE(book.read(path).value(QStringLiteral("origin")).toString(), QString());
            book.keep(path, rows);
        }
        SectionBook book(file);
        QCOMPARE(book.read(path).value(QStringLiteral("origin")).toString(), QStringLiteral("own"));
        QCOMPARE(book.read(path).value(QStringLiteral("sections")).toList(), rows);
        book.keep(path, {}); // 全部消したことも覚える
        QCOMPARE(book.read(path).value(QStringLiteral("origin")).toString(), QStringLiteral("own"));
        book.forget(path);
        QCOMPARE(SectionBook(file).read(path).value(QStringLiteral("origin")).toString(), QString());
    }

    // 本物の ffmpeg で、暗転と無音の重なりを見つける
    void searchesRealFile()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg が無い");
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("動画 1.mkv"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"),
             QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=160x90:r=10:d=12"),
             QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("color=black:s=160x90:r=10:d=1"),
             QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc=s=160x90:r=10:d=17"),
             QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
             QStringLiteral("sine=d=30,volume='if(between(t,12,13),0,1)':eval=frame"),
             QStringLiteral("-filter_complex"), QStringLiteral("[0][1][2]concat=n=3,format=yuv420p[v]"),
             QStringLiteral("-map"), QStringLiteral("[v]"), QStringLiteral("-map"), QStringLiteral("3:a"),
             QStringLiteral("-c:v"), QStringLiteral("ffv1"), QStringLiteral("-c:a"), QStringLiteral("flac"), path}), 0);
        SectionBook book(dir.filePath(QStringLiteral("s.json")));
        QSignalSpy done(&book, &SectionBook::searched);
        book.search(path, 30, true);
        QVERIFY(book.searching().contains(path));
        QVERIFY(done.wait(20000));
        QVERIFY(book.searching().isEmpty());
        const QVariantMap result = book.read(path);
        QCOMPARE(result.value(QStringLiteral("origin")).toString(), QStringLiteral("found"));
        const QVariantList rows = result.value(QStringLiteral("sections")).toList();
        QCOMPARE(rows.size(), 2);
        QVERIFY(std::abs(rows[1].toMap().value(QStringLiteral("start")).toDouble() - 13) < 0.2);
    }
};

QTEST_GUILESS_MAIN(SectionBookTest)
#include "tst_SectionBook.moc"
