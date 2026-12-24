#include "M3u.h"
#include "MediaKind.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

class LibraryTest : public QObject
{
    Q_OBJECT

    static void touch(const QString &path)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

private slots:
    void subtitleNames()
    {
        QVERIFY(Media::isSubtitle(QStringLiteral("/a.b/海.ja.SRT")));
        QVERIFY(!Media::isSubtitle(QStringLiteral("/a.srt/海.mp4")));
        QVERIFY(!Media::isSubtitle(QStringLiteral("srt")));
    }

    void kinds()
    {
        QCOMPARE(Media::kindOfName(QStringLiteral("海.MP4")), MediaKind::Video);
        QCOMPARE(Media::kindOfName(QStringLiteral("朝.flac")), MediaKind::Audio);
        QCOMPARE(Media::kindOfName(QStringLiteral("岬.HEIC")), MediaKind::Image);
        QCOMPARE(Media::kindOfName(QStringLiteral("夜.m3u8")), MediaKind::Playlist);
        QCOMPARE(Media::kindOfName(QStringLiteral("映画.iso")), MediaKind::Disc);
        QCOMPARE(Media::kindOfName(QStringLiteral("メモ")), MediaKind::Other);
    }

    void numbersSortAsNumbers()
    {
        QStringList names{QStringLiteral("10.jpg"), QStringLiteral("2.jpg"), QStringLiteral("1.jpg")};
        std::sort(names.begin(), names.end(), Media::naturalLess);
        QCOMPARE(names, (QStringList{QStringLiteral("1.jpg"), QStringLiteral("2.jpg"), QStringLiteral("10.jpg")}));
    }

    void foldersGiveTheirMusic()
    {
        QTemporaryDir dir;
        touch(dir.filePath(QStringLiteral("a/10.mp3")));
        touch(dir.filePath(QStringLiteral("a/2.mp3")));
        touch(dir.filePath(QStringLiteral("a/絵.jpg")));
        touch(dir.filePath(QStringLiteral("b/video_ts/video_ts.ifo")));
        const QStringList found = Media::collectAudio({dir.filePath(QStringLiteral("a"))});
        QCOMPARE(found.size(), 2);
        QVERIFY(found.first().endsWith(QStringLiteral("/2.mp3")));
        QCOMPARE(Media::kindOfPath(dir.filePath(QStringLiteral("a"))), MediaKind::Folder);
        QCOMPARE(Media::kindOfPath(dir.filePath(QStringLiteral("b"))), MediaKind::Disc);
    }

    void playlistReads()
    {
        int skipped = 0;
        const auto entries = M3u::parse(QStringLiteral("#EXTM3U\r\n#EXTINF:250,誰か - 朝\r\n朝.flac\r\n\r\n"
                                                       "http://example.com/x.mp3\r\n/音/夜.mp3\r\n"
                                                       "file:///%E9%9F%B3/a%20b.mp3\r\n../隣/c.mp3\r\n"),
                                        QStringLiteral("/曲"), &skipped);
        QCOMPARE(skipped, 1);
        QCOMPARE(entries.size(), 4);
        QCOMPARE(entries[0], (M3u::Entry{QStringLiteral("/曲/朝.flac"), QStringLiteral("誰か - 朝"), 250}));
        QCOMPARE(entries[1].path, QStringLiteral("/音/夜.mp3"));
        QCOMPARE(entries[1].title, QString());
        QCOMPARE(entries[2].path, QStringLiteral("/音/a b.mp3"));
        QCOMPARE(entries[3].path, QStringLiteral("/隣/c.mp3"));
    }

    void playlistComesBack()
    {
        const QList<M3u::Entry> entries{
            {QStringLiteral("/曲/朝.flac"), QStringLiteral("朝"), 250},
            {QStringLiteral("/曲/#1.mp3"), QString(), 0},
            {QStringLiteral("/別/夜.mp3"), QStringLiteral("夜"), 0},
        };
        const QString text = M3u::write(entries, QStringLiteral("/曲"));
        QVERIFY(text.contains(QStringLiteral("\n朝.flac\n")));
        QVERIFY(text.contains(QStringLiteral("\n./#1.mp3\n")));
        QVERIFY(text.contains(QStringLiteral("\n/別/夜.mp3\n")));
        QCOMPARE(M3u::parse(text, QStringLiteral("/曲")), entries);
    }
};

QTEST_GUILESS_MAIN(LibraryTest)
#include "tst_Library.moc"
