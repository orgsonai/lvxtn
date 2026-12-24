#include "PictureCache.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>

class PictureCacheTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QStringList m_files;

    static QStringList names(const QStringList &paths)
    {
        QStringList list;
        for (const QString &path : paths)
            list << path.section(QLatin1Char('/'), -1).section(QLatin1Char('.'), 0, 0);
        return list;
    }

private slots:
    void initTestCase()
    {
        for (int i = 0; i < 10; ++i) {
            QImage image(100, 50, QImage::Format_RGB32); // 1 枚 20000 バイト
            image.fill(QColor(i * 20, 0, 0));
            m_files << m_dir.filePath(QStringLiteral("%1.png").arg(i));
            QVERIFY(image.save(m_files.last()));
        }
    }

    void readsTheWayYouGo()
    {
        PictureCache cache;
        cache.around(m_files, 4, 1, 3, 1 << 30);
        cache.wait();
        QCOMPARE(names(cache.held()), QStringList({"2", "3", "4", "5", "6", "7"}));
        cache.around(m_files, 3, -1, 3, 1 << 30); // 戻り始めた
        cache.wait();
        QCOMPARE(names(cache.held()), QStringList({"0", "1", "2", "3", "4", "5"}));
        cache.around(m_files, 3, 1, 5, 50000); // 2 枚しか置けない
        cache.wait();
        QCOMPARE(names(cache.held()), QStringList({"3", "4"}));
        QCOMPARE(cache.get(m_files[4]).pixelColor(1, 1).red(), 80);
        cache.around(m_files, 3, 1, 0, 1 << 30); // 先に読まない設定
        cache.wait();
        QVERIFY(cache.held().isEmpty());
        QCOMPARE(cache.get(m_files[9]).pixelColor(1, 1).red(), 180); // それでも出せる
        QVERIFY(cache.held().isEmpty());
    }

    void seesNewContents()
    {
        PictureCache cache;
        const QString path = m_dir.filePath(QStringLiteral("替わる.png"));
        QImage image(10, 10, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));
        cache.around({path}, 0, 1, 2, 1 << 30);
        cache.wait();
        QCOMPARE(cache.get(path).pixelColor(1, 1), QColor(Qt::red));
        QThread::msleep(5);
        QImage bigger(20, 10, QImage::Format_RGB32);
        bigger.fill(Qt::blue);
        QVERIFY(bigger.save(path));
        QCOMPARE(cache.get(path).pixelColor(1, 1), QColor(Qt::blue));
    }

    void brokenFile()
    {
        PictureCache cache;
        QFile file(m_dir.filePath(QStringLiteral("壊れ.png")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("画像ではない");
        file.close();
        QString error;
        QVERIFY(cache.get(file.fileName(), &error).isNull());
        QVERIFY(!error.isEmpty());
        cache.around({m_files[0], file.fileName(), m_files[1]}, 0, 1, 2, 1 << 30);
        cache.wait();
        QCOMPARE(names(cache.held()), QStringList({"0", "1"}));
    }

    // 速くめくりながら、いろいろなスレッドから読む
    void manyAtOnce()
    {
        PictureCache cache;
        QThreadPool pool;
        pool.setMaxThreadCount(8);
        std::atomic_int wrong = 0;
        for (int i = 0; i < 400; ++i) {
            const int n = i * 7 % 10;
            cache.around(m_files, n, i % 3 ? 1 : -1, 4, 100000);
            pool.start([&, n, path = m_files.at(n)] { wrong += cache.get(path).pixelColor(1, 1).red() != n * 20; });
        }
        pool.waitForDone();
        cache.wait();
        QCOMPARE(wrong.load(), 0);
        QVERIFY(cache.held().size() <= 5);
    }
};

QTEST_GUILESS_MAIN(PictureCacheTest)
#include "tst_PictureCache.moc"
