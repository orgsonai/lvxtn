#include "CubeLut.h"

#include <QTest>

class CubeLutTest : public QObject
{
    Q_OBJECT

    // 赤と青を入れ替える、1 辺 2 の表
    static QByteArray swapped()
    {
        QByteArray text = "TITLE \"入れ替え\"\r\n# 説明\r\nLUT_3D_SIZE 2\r\n";
        for (int b = 0; b < 2; ++b)
            for (int g = 0; g < 2; ++g)
                for (int r = 0; r < 2; ++r)
                    text += QByteArray::number(b) + " " + QByteArray::number(g) + " " + QByteArray::number(r) + "\r\n";
        return text;
    }

private slots:
    void solid()
    {
        const CubeLut lut = CubeLut::parse(swapped());
        QVERIFY2(lut.valid(), qPrintable(lut.error()));
        QVERIFY((lut.at({0.2f, 0.5f, 0.9f}) - QVector3D(0.9f, 0.5f, 0.2f)).length() < 0.001f);
        const QImage strip = lut.strip();
        QCOMPARE(strip.size(), QSize(4, 2));
        QCOMPARE(strip.pixel(1, 0), qRgb(0, 0, 255)); // 赤だけ → 青
        QCOMPARE(strip.pixel(2, 0), qRgb(255, 0, 0)); // 青だけ → 赤
        QCOMPARE(strip.pixel(0, 1), qRgb(0, 255, 0));
    }

    void flat()
    {
        const CubeLut lut = CubeLut::parse("LUT_1D_SIZE 3\n0 0 1\n0.25 0.5 0.5\n1 1 0\n");
        QVERIFY(lut.valid());
        QVERIFY((lut.at({0.5f, 0.25f, 1}) - QVector3D(0.25f, 0.25f, 0)).length() < 0.001f);
        QCOMPARE(lut.strip().size(), QSize(64 * 64, 64));
    }

    void domain()
    {
        const CubeLut lut = CubeLut::parse("LUT_1D_SIZE 2\nDOMAIN_MIN 0 0 0\nDOMAIN_MAX 2 2 2\n0 0 0\n1 1 1\n");
        QVERIFY((lut.at({1, 1, 1}) - QVector3D(0.5f, 0.5f, 0.5f)).length() < 0.001f);
    }

    void refuses()
    {
        for (const QByteArray &text : {QByteArray(), QByteArray("ただの文章"), QByteArray("LUT_3D_SIZE 2\n0 0 0\n"),
                                       QByteArray("LUT_3D_SIZE 999\n"), swapped() + "0 0 0\n", swapped() + "x\n",
                                       QByteArray("LUT_1D_SIZE 2\nDOMAIN_MAX 0 0 0\n0 0 0\n1 1 1\n"),
                                       QByteArray("LUT_1D_SIZE 2\nLUT_3D_SIZE 2\n0 0 0\n1 1 1\n")}) {
            const CubeLut lut = CubeLut::parse(text);
            QVERIFY(!lut.valid());
            QVERIFY(!lut.error().isEmpty());
            QVERIFY(lut.strip().isNull());
        }
    }
};

QTEST_APPLESS_MAIN(CubeLutTest)
#include "tst_CubeLut.moc"
