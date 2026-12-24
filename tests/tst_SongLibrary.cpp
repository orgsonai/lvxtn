#include "SongLibrary.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class SongLibraryTest : public QObject
{
    Q_OBJECT

    using Song = SongLibrary::Song;
    static Song song(const char *path, const char *title, const char *artist, const char *album, int track, const char *whole = "")
    {
        return {QString::fromUtf8(path), {}, QString::fromUtf8(title), QString::fromUtf8(artist), QString::fromUtf8(whole),
                QString::fromUtf8(album), 0, track, true};
    }
    static QStringList text(const QList<SongLibrary::Row> &rows)
    {
        QStringList list;
        for (const SongLibrary::Row &row : rows)
            list << row.kind.left(1) + QLatin1Char(' ') + row.text + (row.sub.isEmpty() ? QString() : QLatin1Char('/') + row.sub)
                    + (row.count ? QStringLiteral(" %1").arg(row.count) : QString());
        return list;
    }
    static QList<Song> some()
    {
        return {song("/m/a/1.flac", "朝", "みずき", "海", 2),
                song("/m/a/2.flac", "ナミ", "みずき", "海", 1),
                song("/m/b/1.flac", "One", "ABBA", "集めた歌", 1),
                song("/m/b/2.flac", "Two", "Abba", "集めた歌", 2),
                song("/m/b/3.flac", "三", "みずき", "集めた歌", 10),
                song("/m/c/x.flac", "x", "誰か", "式典", 1, "オーケストラ"),
                song("/m/無名.mp3", "", "", "", 0)};
    }

private slots:
    void lists()
    {
        const auto songs = some();
        QCOMPARE(text(SongLibrary::rows(songs, "artist", {}, {})),
                 (QStringList{"a ABBA 2", "a オーケストラ 1", "a みずき 3", "a アーティスト名なし 1"}));
        QCOMPARE(text(SongLibrary::rows(songs, "artist", SongLibrary::plain("みずき"), {})),
                 (QStringList{"h 海 2", "s ナミ", "s 朝", "h 集めた歌 1", "s 三"}));
        QCOMPARE(text(SongLibrary::rows(songs, "artist", QStringLiteral(""), {})), (QStringList{"h アルバム名なし 1", "s 無名"}));
        const QStringList albums = text(SongLibrary::rows(songs, "album", {}, {}));
        QCOMPARE(albums.size(), 4);
        QVERIFY(albums.contains("a 集めた歌 3")); // 何人もいるので、名前は出さない
        QVERIFY(albums.contains("a 式典/オーケストラ 1"));
        QCOMPARE(text(SongLibrary::rows(songs, "album", SongLibrary::albumPlace(songs[2]), {})),
                 (QStringList{"h 集めた歌 3", "s One/ABBA", "s Two/Abba", "s 三/みずき"}));
    }

    void finds()
    {
        const auto songs = some();
        const auto count = [&](const char *words) {
            const auto rows = SongLibrary::rows(songs, "artist", {}, QString::fromUtf8(words));
            return std::count_if(rows.begin(), rows.end(), [](const auto &row) { return row.kind == "song"; });
        };
        QCOMPARE(count("なみ"), 1);          // かなの種類は問わない
        QCOMPARE(count("ａｂｂａ"), 2);     // 全角でも
        QCOMPARE(count("みずき 集め"), 1);  // 両方を含むもの
        QCOMPARE(count("無名"), 1);         // 曲名が無ければファイル名
        QCOMPARE(count("ない言葉"), 0);
    }

    void discFoldersAreOneAlbum()
    {
        const Song a = song("/m/二枚組/CD1/1.flac", "a", "甲", "二枚組", 1);
        const Song b = song("/m/二枚組/Disc 2/1.flac", "b", "乙", "二枚組", 1);
        const Song c = song("/m/別/1.flac", "c", "乙", "二枚組", 1);
        QCOMPARE(SongLibrary::albumPlace(a), SongLibrary::albumPlace(b));
        QVERIFY(SongLibrary::albumPlace(a) != SongLibrary::albumPlace(c));
    }

    void splitsCueSheets()
    {
        QTemporaryDir home;
        QDir dir(home.path());
        QVERIFY(dir.mkpath("音楽"));
        const auto make = [&](const QString &name) {
            return QProcess::execute("ffmpeg", {"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=3", "-metadata",
                                                "title=全部", "-metadata", "artist=誰か", "-metadata", "album=ファイルの盤名",
                                                dir.filePath(name)});
        };
        const auto write = [&](const QString &name, const QString &text) {
            QFile file(dir.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) > 0;
        };
        const QString one = "TITLE \"海\"\nPERFORMER \"みずき\"\nFILE \"1.flac\" WAVE\n"
                            "TRACK 01 AUDIO\nTITLE \"朝\"\nINDEX 01 00:00:00\n"
                            "TRACK 02 AUDIO\nTITLE \"昼\"\nINDEX 01 00:01:00\n"
                            "TRACK 03 AUDIO\nTITLE \"夜\"\nPERFORMER \"客\"\nINDEX 01 00:02:00\n";
        QCOMPARE(make("音楽/1.flac"), 0);
        QCOMPARE(make("音楽/2.flac"), 0);
        QCOMPARE(make("音楽/3.flac"), 0);
        QVERIFY(write("音楽/1.cue", one));
        QVERIFY(write("音楽/1 (写し).cue", one)); // 同じ曲を 2 度は出さない
        // 盤名が無ければファイルのもので補う
        QVERIFY(write("音楽/2.cue", "FILE \"2.flac\" WAVE\nTRACK 01 AUDIO\nTITLE \"い\"\nINDEX 01 00:00:00\n"
                                    "TRACK 02 AUDIO\nTITLE \"ろ\"\nINDEX 01 00:01:37\n"));
        QVERIFY(write("音楽/3.cue", "FILE \"3.flac\" WAVE\nTRACK 01 AUDIO\nTITLE \"1 曲だけ\"\nINDEX 01 00:00:00\n"));

        const QString file = dir.filePath("library.json");
        const auto names = [](const SongLibrary &library) {
            QStringList all;
            for (const QString &key : library.shownSongs())
                all << library.entry(key).title;
            return all;
        };
        {
            SongLibrary library(file);
            library.addFolder(QUrl::fromLocalFile(dir.filePath("音楽")));
            QTRY_COMPARE(library.songCount(), 6);
            QTRY_COMPARE(library.left(), 0);
            library.setWords("海");
            QTRY_COMPARE(names(library), (QStringList{"朝", "昼", "夜"}));
            const M3u::Entry noon = library.entry(library.shownSongs().at(1));
            QCOMPARE(noon.path, dir.filePath("音楽/1.flac"));
            QCOMPARE(noon.start, 1.0);
            QCOMPARE(noon.end, 2.0);
            QCOMPARE(noon.track, 2);
            QCOMPARE(library.entry(library.shownSongs().at(2)).artist, QStringLiteral("客"));
            library.setWords("ファイルの盤名");
            QCOMPARE(names(library), (QStringList{"全部", "い", "ろ"}));
        }
        SongLibrary library(file); // 覚えた後でも同じ
        library.setWords("ファイルの盤名");
        QCOMPARE(names(library), (QStringList{"全部", "い", "ろ"}));
        QCOMPARE(library.entry(library.shownSongs().at(2)).start, 1 + 37 / 75.0);
        QCOMPARE(library.entry("/よそ/の\n曲.mp3").path, QStringLiteral("/よそ/の\n曲.mp3"));

        // CUE シートを直すと曲も替わり、消すと 1 つの曲へ戻る
        QVERIFY(write("音楽/2.cue", "FILE \"2.flac\" WAVE\nTRACK 01 AUDIO\nTITLE \"は\"\nINDEX 01 00:00:00\n"
                                    "TRACK 02 AUDIO\nTITLE \"に\"\nINDEX 01 00:01:00\n"));
        library.refresh();
        QTRY_COMPARE(names(library), (QStringList{"全部", "は", "に"}));
        QVERIFY(QFile::remove(dir.filePath("音楽/2.cue")));
        library.refresh();
        QTRY_COMPARE(library.songCount(), 5);
        QTRY_COMPARE(library.left(), 0);
        QTRY_COMPARE(names(library), (QStringList{"全部", "全部"}));
    }

    void twoSheetsStayApart()
    {
        Song a = song("/m/A面.flac", "a1", "甲", "盤", 1), a2 = a, b = a, b2 = a;
        a.end = a2.start = 10;
        a2.title = "a2";
        a2.track = 2;
        b.path = b2.path = "/m/B面.flac";
        b.title = "b1";
        b.end = b2.start = 10;
        b2.title = "b2";
        b2.track = 2;
        QCOMPARE(text(SongLibrary::rows({b2, a2, b, a}, "album", SongLibrary::albumPlace(a), {})),
                 (QStringList{"h 盤/甲 4", "s a1", "s a2", "s b1", "s b2"}));
    }

    void readsFoldersAndRemembers()
    {
        QTemporaryDir home;
        QDir dir(home.path());
        QVERIFY(dir.mkpath("音楽/海"));
        const auto make = [&](const QString &name, const QString &title) {
            return QProcess::execute("ffmpeg", {"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=0.2", "-metadata",
                                                "title=" + title, "-metadata", "artist=みずき", "-metadata", "album=海",
                                                "-metadata", "album_artist=みずき", "-metadata", "track=1/2", dir.filePath(name)});
        };
        QCOMPARE(make("音楽/海/1.flac", "朝"), 0);
        QCOMPARE(make("音楽/2.mp3", "夜"), 0);
        QFile broken(dir.filePath("音楽/壊れ.mp3"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("x");
        broken.close();
        QFile other(dir.filePath("音楽/絵.jpg"));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.close();
        const QString file = dir.filePath("library.json");
        {
            SongLibrary library(file);
            const QAbstractItemModelTester tester(&library, QAbstractItemModelTester::FailureReportingMode::QtTest);
            library.addFolder(QUrl::fromLocalFile(dir.filePath("音楽")));
            library.addFolder(QUrl::fromLocalFile(dir.filePath("音楽/"))); // 同じ所
            QCOMPARE(library.folders().size(), 1);
            QTRY_COMPARE(library.songCount(), 3);
            QTRY_COMPARE(library.left(), 0);
            QTRY_COMPARE(library.rowCount(), 2); // みずき、名前なし
            library.enter(library.data(library.index(0), SongLibrary::PlaceRole).toString());
            QCOMPARE(library.inside(), QStringLiteral("みずき"));
            QCOMPARE(library.shownSongs().size(), 2);
            QCOMPARE(library.songsAt(0).size(), 2); // 見出し
            QCOMPARE(library.songsAt(1).size(), 1);
            library.leave();
            QCOMPARE(library.songsAt(0).size(), 2);
            QCOMPARE(library.songsAt(9), QStringList());
            library.setBy("album");
            QCOMPARE(library.inside(), QString());
            library.setWords("夜");
            QCOMPARE(library.shownSongs(), QStringList{dir.filePath("音楽/2.mp3")});
            library.setWords("");
        }
        QVERIFY(QFile::remove(dir.filePath("音楽/2.mp3")));
        SongLibrary library(file);
        QCOMPARE(library.songCount(), 3); // 見直す前から出る
        library.start();
        QTRY_COMPARE(library.songCount(), 2);
        QCOMPARE(library.left(), 0);

        // 外したディスクの曲は、消さずに残す
        QVERIFY(dir.rename("音楽", "よそ"));
        library.refresh();
        QTRY_VERIFY(!library.scanning());
        QCOMPARE(library.songCount(), 2);
        library.removeFolder(dir.filePath("音楽"));
        QCOMPARE(library.songCount(), 0);
        QVERIFY(QFile::exists(dir.filePath("よそ/海/1.flac")));
    }
};

QTEST_GUILESS_MAIN(SongLibraryTest)
#include "tst_SongLibrary.moc"
