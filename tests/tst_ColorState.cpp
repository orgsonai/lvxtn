#include "ColorState.h"

#include <QTest>
#include <QVector4D>

class ColorStateTest : public QObject
{
    Q_OBJECT

    static bool near(QVector4D a, QVector4D b) { return (a - b).length() < 0.002f; }
    static float light(QVector4D c) { return 0.2126f * c.x() + 0.7152f * c.y() + 0.0722f * c.z(); }

private slots:
    void zeroChangesNothing()
    {
        ColorState s;
        QVERIFY(s.plain());
        const QVector4D c(0.2f, 0.5f, 0.9f, 1);
        QVERIFY(near(s.matrix() * c, c));
        QCOMPARE(s.power(), 1.0);
    }

    void eachDoesItsJob()
    {
        const QVector4D orange(0.9f, 0.5f, 0.1f, 1);
        const QVector4D grey(0.5f, 0.5f, 0.5f, 1);
        ColorState s;
        s.setProperty("saturation", -100);
        const QVector4D none = s.matrix() * orange; // 白黒
        QVERIFY(qAbs(none.x() - none.z()) < 0.001f && qAbs(light(none) - light(orange)) < 0.001f);
        s.reset();

        s.setProperty("contrast", 100); // 真ん中の灰色は動かない
        QVERIFY(near(s.matrix() * grey, grey));
        QVERIFY(near(s.matrix() * QVector4D(0.6f, 0.6f, 0.6f, 1), {0.7f, 0.7f, 0.7f, 1}));
        s.reset();

        for (int hue : {-100, 30, 100}) { // 灰色に色が付かず、明るさも変わらない
            s.setProperty("hue", hue);
            QVERIFY(near(s.matrix() * grey, grey));
            QVERIFY(qAbs(light(s.matrix() * orange) - light(orange)) < 0.002f);
        }
        s.reset();

        s.setProperty("temperature", 50);
        const QVector4D warm = s.matrix() * grey;
        QVERIFY(warm.x() > warm.y() && warm.y() > warm.z());
        QVERIFY(qAbs(light(warm) - 0.5f) < 0.001f);
        s.reset();
        s.setProperty("gamma", 100);
        QCOMPARE(s.power(), 0.5);
        s.reset();
        QVERIFY(s.plain());
    }
};

QTEST_APPLESS_MAIN(ColorStateTest)
#include "tst_ColorState.moc"
