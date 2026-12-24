#include "Cue.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class CueTest : public QObject
{
    Q_OBJECT

private slots:
    void splitsOneFile()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("海の Album.flac")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QString text = QStringLiteral(
            "\uFEFFREM GENRE Rock\r\nPERFORMER \"みんな\"\r\nTITLE \"海の \"\r\n"
            "FILE \"C:\\rip\\海の Album.wav\" WAVE\r\n" // 実物は flac
            "  TRACK 01 AUDIO\r\n    TITLE \"朝\"\r\n    INDEX 01 00:00:00\r\n"
            "  TRACK 02 AUDIO\r\n    TITLE \"港\"\r\n    PERFORMER \"誰か\"\r\n    INDEX 00 03:58:00\r\n    INDEX 01 04:00:15\r\n"
            "  TRACK 03 AUDIO\r\n    INDEX 01 75:30:00\r\n");
        const QList<M3u::Entry> tracks = Cue::parse(text, dir.filePath(QStringLiteral("海.cue")));
        QCOMPARE(tracks.size(), 3);
        QCOMPARE(tracks[0].path, file.fileName());
        QCOMPARE(tracks[0].title, QStringLiteral("朝"));
        QCOMPARE(tracks[0].artist, QStringLiteral("みんな"));
        QCOMPARE(tracks[0].album, QStringLiteral("海の"));
        QCOMPARE(tracks[0].start, 0.0);
        QCOMPARE(tracks[0].end, 240.2); // 曲の前の間は、前の曲に入る
        QCOMPARE(tracks[0].duration, 240.2);
        QCOMPARE(tracks[1].artist, QStringLiteral("誰か"));
        QCOMPARE(tracks[1].start, 240.2);
        QCOMPARE(tracks[2].start, 4530.0);
        QCOMPARE(tracks[2].end, 0.0); // 最後まで
        QCOMPARE(tracks[2].track, 3);

        // M3U8 に書いて読んでも同じ
        QList<M3u::Entry> rounded = M3u::parse(M3u::write(tracks, dir.path()), dir.path());
        for (qsizetype i = 0; i < rounded.size(); ++i)
            rounded[i].duration = tracks[i].duration; // 長さは秒までしか書かない
        QCOMPARE(rounded, tracks);
    }

    void oneFilePerTrack()
    {
        QTemporaryDir dir;
        const QList<M3u::Entry> tracks = Cue::parse(
            QStringLiteral("FILE \"1.wav\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\nFILE \"2.wav\" WAVE\nTRACK 02 AUDIO\nINDEX 01 00:00:00\n"
                           "FILE d.bin BINARY\nTRACK 03 MODE1/2352\nINDEX 01 00:00:00\n"),
            dir.filePath(QStringLiteral("a.cue")));
        QCOMPARE(tracks.size(), 2); // データの曲は入れない
        QVERIFY(!tracks[0].part());
        QVERIFY(!tracks[1].part());
        QVERIFY(tracks[1].path.endsWith(QStringLiteral("/2.wav")));
    }

    void nonsense()
    {
        QVERIFY(Cue::parse(QStringLiteral("こんにちは\nTRACK\nINDEX 01 00:00:00\n"), QStringLiteral("/a.cue")).isEmpty());
        QVERIFY(Cue::parse({}, QStringLiteral("/a.cue")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(CueTest)
#include "tst_Cue.moc"
