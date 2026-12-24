#include "AnimatedPicture.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

class AnimatedPictureTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QUrl url(const QString &name) const { return QUrl::fromLocalFile(m_dir.filePath(name)); }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        for (const char *name : {"動く.gif", "一枚.gif"}) {
            const bool one = QByteArray(name).startsWith("一");
            QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
                                       {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                        QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=64x48:r=20"),
                                        QStringLiteral("-frames:v"), one ? QStringLiteral("1") : QStringLiteral("8"),
                                        m_dir.filePath(QString::fromUtf8(name))}),
                     0);
        }
    }

    void stepsBothWays()
    {
        QVERIFY(AnimatedPicture::moves(url(QStringLiteral("動く.gif"))));
        QVERIFY(!AnimatedPicture::moves(url(QStringLiteral("一枚.gif"))));
        QVERIFY(!AnimatedPicture::moves(url(QStringLiteral("無い.gif"))));

        AnimatedPicture p;
        QSignalSpy ready(&p, &AnimatedPicture::ready);
        p.setSource(url(QStringLiteral("動く.gif")));
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.first().first().toSize(), QSize(64, 48));
        QCOMPARE(p.frameCount(), 8);
        QVERIFY(p.playing());
        QTRY_VERIFY(p.frame() > 1); // 自分で進む

        p.setPlaying(false);
        while (p.frame() != 0)
            p.step(-1);
        QList<QImage> images{p.image()};
        for (int i = 1; i < 8; ++i) {
            p.step(1);
            images << p.image();
            QCOMPARE(p.frame(), i);
        }
        QVERIFY(images[0] != images[7]);
        p.step(1); // 終わりの次は頭
        QCOMPARE(p.frame(), 0);
        p.step(-1);
        QCOMPARE(p.frame(), 7);
        for (int i = 6; i >= 0; --i) { // 戻っても、進んだ時と同じ絵
            p.step(-1);
            QCOMPARE(p.image(), images[i]);
        }
        QVERIFY(!p.playing());

        // 頭からいきなり最後へ戻る時は、覚えていないので読んで作る
        AnimatedPicture fresh;
        fresh.setSource(url(QStringLiteral("動く.gif")));
        fresh.step(-1);
        QCOMPARE(fresh.image(), images[7]);
    }
};

QTEST_MAIN(AnimatedPictureTest)
#include "tst_AnimatedPicture.moc"
