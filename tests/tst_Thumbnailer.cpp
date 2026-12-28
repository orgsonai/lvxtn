#include "Thumbnailer.h"

#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <memory>

class ThumbnailerTest : public QObject
{
    Q_OBJECT

private slots:
    void namesFollowTheRule()
    {
        // freedesktop の決まりに載っている例
        QVERIFY(Thumbnailer::cacheFile(QStringLiteral("/home/jens/photos/me.png"))
                    .endsWith(QStringLiteral("/thumbnails/large/c6ee772d9e49320e97ec29a7eb5b1697.png")));
    }

    void makesAndReuses()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg が無い");
        QTemporaryDir dir;
        qputenv("XDG_CACHE_HOME", QFile::encodeName(dir.filePath(QStringLiteral("cache"))));
        const QString path = dir.filePath(QStringLiteral("海 #1.mkv"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
             QStringLiteral("-i"), QStringLiteral("color=red:s=640x320:r=5:d=4"), QStringLiteral("-c:v"),
             QStringLiteral("ffv1"), path}), 0);
        const std::atomic_bool go = false;
        const QImage image = Thumbnailer::video(path, go);
        QCOMPARE(image.size(), QSize(256, 128));
        QVERIFY(qRed(image.pixel(10, 10)) > 200);

        const QString cached = Thumbnailer::cacheFile(path);
        QCOMPARE(QFile::permissions(cached) & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        QVERIFY(QImage(cached).text(QStringLiteral("Thumb::URI")).endsWith(QStringLiteral("/%E6%B5%B7%20%231.mkv")));

        // 2 度目は置いてあるものを使う。動画が変わったら作り直す
        QImage marked(cached);
        marked.fill(Qt::blue);
        QVERIFY(marked.save(cached));
        QCOMPARE(qBlue(Thumbnailer::video(path, go).pixel(10, 10)), 255);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime));
        file.close();
        QVERIFY(qRed(Thumbnailer::video(path, go).pixel(10, 10)) > 200);
    }

    void overTheNetwork()
    {
        QVERIFY(Thumbnailer::partly(QStringLiteral("/run/user/1000/kio-fuse-AbC/smb/nas/a.mkv")));
        QVERIFY(Thumbnailer::partly(QStringLiteral("/run/user/1000/gvfs/smb-share:server=nas,share=v/a.mkv")));
        QVERIFY(Thumbnailer::partly(QStringLiteral("/mnt/nas/a.mkv")));
        QVERIFY(!Thumbnailer::partly(QStringLiteral("/run/user/1000/kio-fuse-AbC/webdav/nas/a.mkv")));

        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg が無い");
        QTemporaryDir dir;
        qputenv("XDG_CACHE_HOME", QFile::encodeName(dir.filePath(QStringLiteral("cache"))));
        const QString path = dir.filePath(QStringLiteral("a.mkv"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
             QStringLiteral("-i"), QStringLiteral("color=red:s=640x320:r=5:d=2"), QStringLiteral("-c:v"),
             QStringLiteral("ffv1"), path}), 0);
        const std::atomic_bool go = false;
        QVERIFY(Thumbnailer::video(path, go, Thumbnailer::From::Kept).isNull()); // 作らない
        // 再生が読み込みを待っている間は休み、済んだら作る
        Thumbnailer::hold(1);
        QImage made;
        std::unique_ptr<QThread> thread(QThread::create([&] { made = Thumbnailer::video(path, go, Thumbnailer::From::Away); }));
        thread->start();
        QVERIFY(!thread->wait(700));
        Thumbnailer::hold(-1);
        QVERIFY(thread->wait(20000));
        QCOMPARE(made.size(), QSize(256, 128));
        QVERIFY(!Thumbnailer::video(path, go, Thumbnailer::From::Kept).isNull()); // 作ってあれば出す
    }

    void showsTheAskedMoment()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg が無い");
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("赤と青 100%.mkv"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
             QStringLiteral("color=red:s=64x32:r=5:d=2[a];color=blue:s=64x32:r=5:d=2[b];[a][b]concat"),
             QStringLiteral("-c:v"), QStringLiteral("ffv1"), path}), 0);
        const std::atomic_bool go = false;
        const QImage early = Thumbnailer::frame(path, 1, go);
        QCOMPARE(early.size(), QSize(256, 128));
        QVERIFY(qRed(early.pixel(10, 10)) > 200);
        QVERIFY(qBlue(Thumbnailer::frame(path, 3, go).pixel(10, 10)) > 200);
        QVERIFY(Thumbnailer::frame(path, 60, go).isNull()); // 動画より後ろ
        QVERIFY(!QFile::exists(Thumbnailer::cacheFile(path)));
    }

    void givesUpQuietly()
    {
        QTemporaryDir dir;
        const QString broken = dir.filePath(QStringLiteral("壊れ.mp4"));
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("x") == 1);
        file.close();
        const std::atomic_bool go = false;
        QVERIFY(Thumbnailer::video(broken, go).isNull());
        QVERIFY(Thumbnailer::video(dir.filePath(QStringLiteral("無い.mp4")), go).isNull());
        const std::atomic_bool stop = true;
        QVERIFY(Thumbnailer::video(broken, stop).isNull());
    }
};

QTEST_GUILESS_MAIN(ThumbnailerTest)
#include "tst_Thumbnailer.moc"
