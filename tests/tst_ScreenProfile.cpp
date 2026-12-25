#include "ScreenProfile.h"

#include <QColorSpace>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <cstdlib>

class ScreenProfileTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString put(const QString &name, const QByteArray &data)
    {
        QFile file(m_dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            return {};
        return file.fileName();
    }

    static bool near(QRgb a, QRgb b)
    {
        return std::abs(qRed(a) - qRed(b)) <= 2 && std::abs(qGreen(a) - qGreen(b)) <= 2 && std::abs(qBlue(a) - qBlue(b)) <= 2;
    }

private slots:
    void changesColors()
    {
        const QString path = put(QStringLiteral("広い.icc"), QColorSpace(QColorSpace::DisplayP3).iccProfile());
        QVERIFY(ScreenProfile::problem(path).isEmpty());
        const QImage strip = ScreenProfile::strip(path);
        constexpr int n = ScreenProfile::side;
        QCOMPARE(strip.size(), QSize(n * n, n));
        QVERIFY(near(strip.pixel(0, 0), qRgb(0, 0, 0)));
        QVERIFY(near(strip.pixel(n * n - 1, n - 1), qRgb(255, 255, 255)));
        QVERIFY(near(strip.pixel(n - 1, 0), qRgb(234, 51, 35))); // 広い色のモニターでは、標準の赤を控えめに出す
    }

    void leavesColorsAlone()
    {
        const QImage strip = ScreenProfile::strip(put(QStringLiteral("標準.icc"), QColorSpace(QColorSpace::SRgb).iccProfile()));
        constexpr int n = ScreenProfile::side;
        QVERIFY(near(strip.pixel(16, 0), qRgb(128, 0, 0)));        // 赤は横
        QVERIFY(near(strip.pixel(0, 16), qRgb(0, 128, 0)));        // 緑は縦
        QVERIFY(near(strip.pixel(16 * n, 0), qRgb(0, 0, 128)));    // 青は正方形ごと
    }

    void refuses()
    {
        for (const QString &path : {m_dir.filePath(QStringLiteral("無い.icc")), put(QStringLiteral("壊れた.icc"), "acsp"), put(QStringLiteral("空.icc"), "")}) {
            QVERIFY(!ScreenProfile::problem(path).isEmpty());
            QVERIFY(ScreenProfile::strip(path).isNull());
        }
    }
};

QTEST_GUILESS_MAIN(ScreenProfileTest)
#include "tst_ScreenProfile.moc"
