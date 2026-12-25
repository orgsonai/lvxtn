#include "M3u.h"
#include "MediaKind.h"
#include "Remote.h"

#include <QTest>

class RemoteTest : public QObject
{
    Q_OBJECT

private slots:
    void writtenPlaces()
    {
        QCOMPARE(Remote::tidy(QStringLiteral(" \\\\nas\\映画\\a b.mkv ")), QStringLiteral("smb://nas/%E6%98%A0%E7%94%BB/a%20b.mkv"));
        QCOMPARE(Remote::tidy(QStringLiteral("//nas/video")), QStringLiteral("smb://nas/video"));
        QCOMPARE(Remote::tidy(QStringLiteral("192.168.10.20/video")), QStringLiteral("smb://192.168.10.20/video"));
        QCOMPARE(Remote::tidy(QStringLiteral("https://a.example/x.mp4?k=1")), QStringLiteral("https://a.example/x.mp4?k=1"));
        QCOMPARE(Remote::tidy(QStringLiteral("/mnt/nas")), QStringLiteral("/mnt/nas"));
        QCOMPARE(Remote::tidy(QStringLiteral("javascript://x")), QString());
        QCOMPARE(Remote::tidy(QStringLiteral("smb://")), QString());
        QCOMPARE(Remote::tidy(QString()), QString());
    }

    void kindsAndNames()
    {
        const QString movie = QStringLiteral("https://a.example/%E6%B5%B7.mkv?key=a.mp3");
        QCOMPARE(Remote::name(movie), QStringLiteral("海.mkv"));
        QCOMPARE(Media::kindOfName(movie), MediaKind::Video);
        QCOMPARE(Media::kindOfName(QStringLiteral("https://a.example/a.mp3")), MediaKind::Audio);
        QCOMPARE(Media::kindOfName(QStringLiteral("https://a.example/live.m3u8")), MediaKind::Video); // 配信の一覧。再生の部品が読む
        QCOMPARE(Media::kindOfName(QStringLiteral("https://a.example/watch")), MediaKind::Video);
        QVERIFY(Remote::direct(movie) && !Remote::mountable(movie) && Remote::away(movie));
        QVERIFY(!Remote::isAddress(QStringLiteral("file:///a.mp4")) && !Remote::away(QStringLiteral("/tmp")));
    }

    void rememberedPlaces()
    {
        QCOMPARE(Remote::steady(QStringLiteral("smb://me:secret@nas/a.mkv")), QStringLiteral("smb://me@nas/a.mkv"));
        QCOMPARE(Remote::steady(QStringLiteral("/run/user/1000/kio-fuse-AbC/smb/me@nas:4450/映画/100%#1.mkv")),
                 QStringLiteral("smb://me@nas:4450/%E6%98%A0%E7%94%BB/100%25%231.mkv"));
        QCOMPARE(Remote::steady(QStringLiteral("/run/user/1000/gvfs/smb-share:server=nas,share=video/a.mkv")),
                 QStringLiteral("smb://nas/video/a.mkv"));
        QCOMPARE(Remote::steady(QStringLiteral("/home/me/a.mkv")), QStringLiteral("/home/me/a.mkv"));
    }

    void otherFilesOnTheSameNas()
    {
        const auto kde = Remote::bases(QStringLiteral("smb://nas/video/%E6%B5%B7.mkv"), QStringLiteral("/run/kio/smb/nas/video/海.mkv"));
        QCOMPARE(Remote::moved(QStringLiteral("smb://nas/music/a%20b.mp3"), kde), QStringLiteral("/run/kio/smb/nas/music/a b.mp3"));
        QCOMPARE(Remote::moved(QStringLiteral("smb://nas2/music/a.mp3"), kde), QString());
        const auto gnome = Remote::bases(QStringLiteral("smb://nas/video/a.mkv"), QStringLiteral("/run/gvfs/smb-share:server=nas,share=video/a.mkv"));
        QCOMPARE(Remote::moved(QStringLiteral("smb://nas/video/b/c.mkv"), gnome), QStringLiteral("/run/gvfs/smb-share:server=nas,share=video/b/c.mkv"));
        QCOMPARE(Remote::moved(QStringLiteral("smb://nas/music/a.mp3"), gnome), QString()); // 別の共有は、別につなぐ
    }

    void playlists()
    {
        const QString text = M3u::write({{QStringLiteral("/run/user/1000/kio-fuse-AbC/smb/nas/映画/a.mkv"), QStringLiteral("海"), 10},
                                         {QStringLiteral("https://a.example/b.mp3"), {}, 0}},
                                        QStringLiteral("/list"));
        QVERIFY(text.contains(QStringLiteral("smb://nas/%E6%98%A0%E7%94%BB/a.mkv\n")));
        int skipped = -1;
        const auto back = M3u::parse(text + QStringLiteral("rtsp://a.example/c\n"), QStringLiteral("/list"), &skipped);
        QCOMPARE(back.size(), 2);
        QCOMPARE(skipped, 1);
        QCOMPARE(back[0].path, QStringLiteral("smb://nas/%E6%98%A0%E7%94%BB/a.mkv"));
        QCOMPARE(back[0].title, QStringLiteral("海"));
        QCOMPARE(back[1].path, QStringLiteral("https://a.example/b.mp3"));
    }
};

QTEST_GUILESS_MAIN(RemoteTest)
#include "tst_Remote.moc"
