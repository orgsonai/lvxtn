#include "Enhancer.h"
#include "Power.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class EnhancerTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QStringList m_files;

    QString models(const char *name)
    {
        QDir(m_dir.path()).mkpath(QString::fromLatin1(name));
        return m_dir.filePath(QString::fromLatin1(name));
    }
    static Enhancer::Settings settings()
    {
        Enhancer::Settings s;
        s.room = {300, 300};
        s.ahead = 2;
        s.memory = 1 << 30;
        return s;
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        for (int i = 0; i < 6; ++i) {
            QImage image(101, 50, QImage::Format_RGB32); // 行の後ろにすき間ができる幅
            image.fill(QColor(i * 40, 0, 0));
            image.setPixelColor(100, 49, Qt::blue);
            m_files << m_dir.filePath(QStringLiteral("%1.png").arg(i));
            QVERIFY(image.save(m_files.last()));
        }
    }

    void onlyAsBigAsNeeded()
    {
        Enhancer::Settings s;
        s.room = {1920, 1080};
        QCOMPARE(Enhancer::target({1280, 720}, s), QSize(1920, 1080));
        QCOMPARE(Enhancer::target({200, 100}, s), QSize(800, 400)); // 写真は 4 倍まで
        s.drawing = true;
        QCOMPARE(Enhancer::target({200, 100}, s), QSize(400, 200)); // イラストは 2 倍まで
        QVERIFY(Enhancer::target({1920, 1080}, s).isEmpty());
        QVERIFY(Enhancer::target({4000, 200}, s).isEmpty()); // 幅はもう足りている
        s.room = {7680, 4320};
        QVERIFY(Enhancer::target({3000, 2000}, s).isEmpty()); // 大きすぎて待たせる
        s.room = {};
        QVERIFY(Enhancer::target({200, 100}, s).isEmpty());
    }

    void makesTheWayYouGo()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        QSignalSpy made(&enhancer, &Enhancer::made);
        QVERIFY(enhancer.ready(m_files[2]).isEmpty());
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QStringList order;
        for (const QList<QVariant> &row : made)
            order << row.first().toString();
        QCOMPARE(order, (QStringList{m_files[2], m_files[3], m_files[4], m_files[1]}));

        const QString place = enhancer.ready(m_files[2]);
        QVERIFY(place.startsWith(QLatin1String("image://better/")));
        const QImage image = enhancer.image(place.section(QLatin1Char('/'), -1).toInt());
        QCOMPARE(image.size(), QSize(300, 149)); // 404x200 を、置く所の幅へ
        QCOMPARE(image.pixelColor(20, 20), QColor(80, 0, 0));
        QVERIFY(image.pixelColor(299, 148).blue() > 200); // 行がずれていない

        made.clear();
        enhancer.around(m_files, 2, 1, settings()); // 同じ頼みは、やり直さない
        enhancer.wait();
        QCOMPARE(made.count(), 0);
        enhancer.around(m_files, 3, 1, settings()); // 1 枚進めば、足りない 1 枚だけ
        enhancer.wait();
        QCOMPARE(made.count(), 1);
        QCOMPARE(made.first().first().toString(), m_files[5]);
        QVERIFY(enhancer.ready(m_files[1]).size() + enhancer.ready(m_files[2]).size() > 0);

        Enhancer::Settings drawing = settings();
        drawing.drawing = true;
        enhancer.around(m_files, 3, 1, drawing); // 種類を替えたら、作り直す
        enhancer.wait();
        QCOMPARE(made.count(), 5);
        enhancer.clear();
        QVERIFY(enhancer.ready(m_files[3]).isEmpty());
    }

    void keepsTransparency()
    {
        QImage image(60, 60, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        for (int y = 0; y < 60; ++y) {
            for (int x = 0; x < 30; ++x)
                image.setPixelColor(x, y, QColor(0, 200, 0));
        }
        const QString path = m_dir.filePath(QStringLiteral("透ける.png"));
        QVERIFY(image.save(path));
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        enhancer.around({path}, 0, 1, settings());
        enhancer.wait();
        const QImage made = enhancer.image(enhancer.ready(path).section(QLatin1Char('/'), -1).toInt());
        QCOMPARE(made.size(), QSize(240, 240));
        QCOMPARE(made.pixelColor(40, 120), QColor(0, 200, 0));
        QCOMPARE(made.pixelColor(200, 120).alpha(), 0);
    }

    void drawsWhatYouZoomInto()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        QSignalSpy made(&enhancer, &Enhancer::closeUpMade);
        enhancer.closeUp(m_files[2], {0, 0, 0.5, 0.5}, 4, 3); // まだ何も頼んでいない
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QCOMPARE(made.count(), 0);
        enhancer.closeUp(m_files[2], {0, 0, 0.5, 0.5}, 2.9, 2.97); // 今あるもので足りる
        enhancer.wait();
        QCOMPARE(made.count(), 0);
        enhancer.closeUp(m_files[2], {0.5, 0.5, 0.5, 0.5}, 3.9, 2.97);
        enhancer.wait();
        QCOMPARE(made.count(), 1);
        const QRectF part = made.first().at(2).toRectF();
        QCOMPARE(part.right(), 1.0);
        QCOMPARE(part.y(), 0.5);
        const QImage piece = enhancer.image(made.first().at(1).toString().section(QLatin1Char('/'), -1).toInt());
        QCOMPARE(piece.size(), QSize(51 * 4, 25 * 4)); // 101x50 の右下
        QCOMPARE(piece.pixelColor(203, 99), QColor(Qt::blue)); // 角の 1 点が、角のまま
        QCOMPARE(piece.pixelColor(100, 50), QColor(80, 0, 0));
        QVERIFY(!enhancer.ready(m_files[2]).isEmpty()); // 全体の方も残っている
    }

    void keepsOnDisk()
    {
        Enhancer::dropKept();
        Enhancer::Settings kept = settings();
        kept.ahead = 0;
        kept.keep = true;
        {
            Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
            enhancer.around(m_files, 2, 1, kept);
            enhancer.wait();
            QVERIFY(!enhancer.ready(m_files[2]).isEmpty());
        }
        QCOMPARE(QDir(Enhancer::keptFolder()).entryList(QDir::Files).size(), 1);
        Enhancer next(QStringLiteral(FAKE), models("no-gpu")); // 作れなくても、残したものは出る
        next.around(m_files, 2, 1, kept);
        next.wait();
        QVERIFY(!next.ready(m_files[2]).isEmpty());
        Enhancer::dropKept();
        QVERIFY(QDir(Enhancer::keptFolder()).entryList(QDir::Files).isEmpty());
    }

    void otherWindowsComeNext()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        QSignalSpy made(&enhancer, &Enhancer::made);
        Enhancer::Settings both = settings();
        both.also = QStringList{m_files[5]};
        enhancer.around(m_files, 1, 1, both);
        enhancer.wait();
        QCOMPARE(made.at(0).first().toString(), m_files[1]);
        QCOMPARE(made.at(1).first().toString(), m_files[5]);
    }

    void knowsTheBattery()
    {
        const auto put = [this](const QString &name, const QByteArray &text) {
            const QString path = m_dir.filePath(QStringLiteral("power/") + name);
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text + '\n');
        };
        const QString root = m_dir.filePath(QStringLiteral("power"));
        QVERIFY(!Power::onBattery(root));
        put(QStringLiteral("mouse/type"), "Battery");
        put(QStringLiteral("mouse/scope"), "Device");
        put(QStringLiteral("mouse/status"), "Discharging");
        QVERIFY(!Power::onBattery(root));
        put(QStringLiteral("BAT0/type"), "Battery");
        put(QStringLiteral("BAT0/status"), "Charging");
        QVERIFY(!Power::onBattery(root));
        put(QStringLiteral("BAT0/status"), "Discharging");
        QVERIFY(Power::onBattery(root));
    }

    void staysQuietWithoutGpu()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("no-gpu"));
        QSignalSpy failed(&enhancer, &Enhancer::failed);
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QCOMPARE(failed.count(), 1); // 何枚頼んでも、知らせるのは 1 度
        QVERIFY(enhancer.ready(m_files[2]).isEmpty());
    }

    void stopsAfterCrashes()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("crash"));
        QSignalSpy failed(&enhancer, &Enhancer::failed);
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QCOMPARE(failed.count(), 1);
    }

    // 動画がコマ落ちしている間は作らず、落ち着いたら続きを作る
    void waitsForVideo()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        enhancer.setYieldTime(100);
        QSignalSpy made(&enhancer, &Enhancer::made);
        enhancer.yieldToVideo(); // 何も頼んでいなければ、関係ない
        QVERIFY(!enhancer.yielding());
        Enhancer::Settings one = settings();
        one.ahead = 0;
        enhancer.around(m_files, 2, 1, one);
        enhancer.wait();
        QCOMPARE(made.count(), 1);
        enhancer.yieldToVideo();
        enhancer.around(m_files, 4, 1, one);
        enhancer.wait();
        QVERIFY(enhancer.yielding());
        QCOMPARE(made.count(), 1);
        QTRY_COMPARE(made.count(), 2);
        QCOMPARE(made.last().first().toString(), m_files[4]);
        QVERIFY(!enhancer.yielding());
    }

    void givesTheMemoryBack()
    {
        Enhancer enhancer(QStringLiteral(FAKE), models("ok"));
        enhancer.setRestAfter(50);
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QVERIFY(enhancer.awake());
        QTRY_VERIFY(!enhancer.awake());
        QVERIFY(!enhancer.ready(m_files[2]).isEmpty()); // 作ったものは残る
        enhancer.around(m_files, 4, 1, settings()); // また始められる
        enhancer.wait();
        QVERIFY(!enhancer.ready(m_files[4]).isEmpty());
    }

    void notInstalled()
    {
        Enhancer enhancer(m_dir.filePath(QStringLiteral("無い")), models("ok"));
        QVERIFY(!enhancer.installed());
        enhancer.around(m_files, 2, 1, settings());
        enhancer.wait();
        QVERIFY(enhancer.ready(m_files[2]).isEmpty());
    }
};

QTEST_GUILESS_MAIN(EnhancerTest)
#include "tst_Enhancer.moc"
