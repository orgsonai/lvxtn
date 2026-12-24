#include "SongDetails.h"

#include <QFile>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStringEncoder>
#include <QTemporaryDir>
#include <QTest>

class SongDetailsTest : public QObject
{
    Q_OBJECT

    static void write(const QString &path, const QByteArray &bytes)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    }

private slots:
    void readsOldJapaneseText()
    {
        const QString text = QStringLiteral("夜明けの歌");
        QCOMPARE(SongDetails::decode(text.toUtf8()), text);
        QStringEncoder old("Shift_JIS");
        if (!old.isValid())
            QSKIP("この環境の Qt は Shift_JIS を読めません");
        QCOMPARE(SongDetails::decode(old(text)), text);
    }

    void fileBesideTheSong()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("朝.flac")), "x");
        write(dir.filePath(QStringLiteral("朝.LRC")), "[00:01.00]<00:01.00>a<00:02.00>&b<00:04.00>\n[00:05.00]c\n");
        write(dir.filePath(QStringLiteral("Cover.JPG")), "x");
        SongDetails song;
        song.open(dir.filePath(QStringLiteral("朝.flac")));
        QCOMPARE(song.lines(), (QStringList{QStringLiteral("a&b"), QStringLiteral("c")}));
        QCOMPARE(song.lineAt(0.9), -1);
        QCOMPARE(song.lineAt(1.0), 0);
        QCOMPARE(song.startOf(1), 5.0);
        QVERIFY(song.karaoke(0));
        QVERIFY(!song.karaoke(1));
        QCOMPARE(song.colored(0, 2.5, Qt::white, Qt::black),
                 QStringLiteral("<font color=\"#ffffff\">a</font><font color=\"#808080\">&amp;</font>"
                                "<font color=\"#000000\">b</font>"));
        QTRY_VERIFY(!song.loading());
        QCOMPARE(song.cover().fileName(), QStringLiteral("Cover.JPG"));
        song.open(dir.filePath(QStringLiteral("ほか.flac"))); // 前の曲の歌詞を残さない
        QVERIFY(song.lines().isEmpty());
    }

    void insideTheSong()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        QTemporaryDir dir;
        const QString picture = dir.filePath(QStringLiteral("絵.png"));
        QImage image(40, 30, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(picture));
        const QString path = dir.filePath(QStringLiteral("曲.mp3"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
                                   {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                                    QStringLiteral("-i"), QStringLiteral("sine=d=1"), QStringLiteral("-i"), picture,
                                    QStringLiteral("-map"), QStringLiteral("0"), QStringLiteral("-map"), QStringLiteral("1"),
                                    QStringLiteral("-c:v"), QStringLiteral("copy"), QStringLiteral("-disposition:v"),
                                    QStringLiteral("attached_pic"), QStringLiteral("-metadata"),
                                    QStringLiteral("lyrics=[00:00.50]中の歌詞"), path}),
                 0);
        SongDetails song;
        song.open(path);
        QTRY_VERIFY(!song.loading());
        QCOMPARE(song.lines(), QStringList{QStringLiteral("中の歌詞")});
        QVERIFY(song.timed());
        QCOMPARE(QImage(song.cover().toLocalFile()).size(), QSize(40, 30));
    }
};

QTEST_GUILESS_MAIN(SongDetailsTest)
#include "tst_SongDetails.moc"
