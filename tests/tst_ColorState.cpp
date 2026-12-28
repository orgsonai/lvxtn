#include "ColorState.h"
#include "ColorTone.h"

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

        s.setProperty("blacks", 100); // 黒は沈み、白は動かない
        QVERIFY((s.matrix() * QVector4D(0.2f, 0.2f, 0.2f, 1)).x() < 0.001f);
        QVERIFY(near(s.matrix() * QVector4D(1, 1, 1, 1), {1, 1, 1, 1}));
        s.reset();
        s.setProperty("cast", 50);
        const QVector4D purple = s.matrix() * grey;
        QVERIFY(purple.x() > purple.y() && qFuzzyCompare(purple.x(), purple.z()) && qAbs(light(purple) - 0.5f) < 0.001f);
        s.reset();
        for (const char *key : {"shadows", "highlights", "blacks", "vibrance", "cast"}) {
            QVERIFY(s.setProperty(key, 7));
            QVERIFY(!s.plain());
            const QVariantMap kept = s.values();
            QCOMPARE(kept.size(), 1);
            s.reset();
            QVERIFY(s.plain());
            s.setValues(kept);
            QCOMPARE(s.property(key).toDouble(), 7.0);
            s.reset();
        }
    }

    void shadowsAndHighlights()
    {
        const auto grey = [](float v, float shadows, float highlights) {
            float r = v, g = v, b = v;
            ColorTone::spread(r, g, b, {shadows, highlights, 0, 0});
            return r;
        };
        QVERIFY(grey(0.1f, 1, 0) > 0.2f && qAbs(grey(0.8f, 1, 0) - 0.8f) < 0.01f); // 影だけが明るくなる
        QVERIFY(grey(0.8f, 0, -1) < 0.7f && qAbs(grey(0.1f, 0, -1) - 0.1f) < 0.01f); // 明るい所だけが沈む
        for (float shadows : {-1.f, -0.5f, 0.f, 0.5f, 1.f}) {
            for (float highlights : {-1.f, -0.5f, 0.f, 0.5f, 1.f}) {
                QCOMPARE(grey(0, shadows, highlights), 0.f);
                QCOMPARE(grey(1, shadows, highlights), 1.f);
                for (int i = 1; i <= 255; ++i) // 明るさの順番が入れ替わらない
                    QVERIFY(grey(float(i) / 255, shadows, highlights) >= grey(float(i - 1) / 255, shadows, highlights));
            }
        }
    }

    void vibrance()
    {
        const auto grown = [](float r, float g, float b) {
            const float before = std::max({r, g, b}) - std::min({r, g, b});
            ColorTone::enrich(r, g, b, {0, 0, 1, 0});
            return (std::max({r, g, b}) - std::min({r, g, b})) / before;
        };
        QVERIFY(grown(0.4f, 0.5f, 0.6f) > 1.7f);  // 薄い青は濃くなる
        QVERIFY(grown(0.1f, 0.3f, 0.95f) < 1.2f); // もう濃い青はあまり変わらない
        QVERIFY(grown(0.8f, 0.65f, 0.5f) < grown(0.5f, 0.65f, 0.8f)); // 肌の色は控えめ
        float r = 0.5f, g = 0.5f, b = 0.5f;
        ColorTone::enrich(r, g, b, {0, 0, 1, 0});
        QVERIFY(qAbs(r - 0.5f) < 0.001f && qAbs(b - 0.5f) < 0.001f);
    }
};

QTEST_APPLESS_MAIN(ColorStateTest)
#include "tst_ColorState.moc"
