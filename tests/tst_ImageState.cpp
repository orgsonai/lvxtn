#include "ImageState.h"

#include <QTest>

class ImageStateTest : public QObject
{
    Q_OBJECT

private slots:
    void fitsAndShowsActualSize()
    {
        ImageState s;
        s.setView({800, 600});
        s.setContent({1600, 600});
        QCOMPARE(s.size(), QSizeF(800, 300));
        QCOMPARE(s.percent(), 50.0);
        s.actual({400, 300});
        QCOMPARE(s.percent(), 100.0);
        QCOMPARE(s.size(), QSizeF(1600, 600));
        s.setPixelRatio(2); // 細かい画面では、同じ大きさが 200% にあたる
        QCOMPARE(s.percent(), 200.0);
        s.fit();
        QVERIFY(s.fitted());
        s.rotate(90);
        QCOMPARE(s.size(), QSizeF(600, 225)); // 縦に 600 px 入る
    }

    void neverLosesThePicture()
    {
        ImageState s;
        s.setView({800, 600});
        s.setContent({800, 600});
        s.zoomBy(2, {400, 300});
        s.panBy({5000, -5000});
        QCOMPARE(s.centre(), QPointF(400 + 1152, 300 - 852)); // 48 px 残る
        for (int i = 0; i < 100; ++i)
            s.zoomBy(0.5, {0, 0});
        QCOMPARE(s.size().width(), 32.0);
        for (int i = 0; i < 100; ++i)
            s.zoomBy(2, {0, 0});
        QCOMPARE(s.percent(), 3200.0);
    }

    void movesOnlyWhenLarger()
    {
        ImageState s;
        s.setView({800, 600});
        s.setContent({800, 600});
        s.panBy({50, 50});
        QVERIFY(s.fitted()); // 全部見えている間は動かない
        s.zoomBy(1.25, {0, 0});
        s.panBy({30, 0});
        QVERIFY(!s.centred());
        s.recentre();
        QVERIFY(s.centred());
        QCOMPARE(s.zoom(), 1.25); // 大きさはそのまま
        s.panBy({30, 0});
        s.zoomBy(0.8, {0, 0});
        QVERIFY(s.fitted()); // 戻せば、真ん中に帰る
        s.zoomBy(0.5, {0, 0});
        QVERIFY(s.centred());
    }

    void zoomKeepsThePoint()
    {
        ImageState s;
        s.setView({800, 600});
        s.setContent({800, 600});
        s.zoomBy(2, {200, 150});
        // 左上から 1/4 の点が、同じ所に残る
        QCOMPARE(s.centre().x() - s.size().width() / 4, 200.0);
        QCOMPARE(s.centre().y() - s.size().height() / 4, 150.0);
    }

    void whereOnThePicture()
    {
        ImageState s;
        s.setView({1920, 1080});
        s.setContent({640, 480});
        QCOMPARE(s.source({200, 500}), QPointF(-1, -1)); // 横の黒い帯
        QCOMPARE(s.source({960, 540}), QPointF(0.5, 0.5));
        s.rotate(90);
        s.zoomBy(2, {960, 540});
        s.panBy({162, 216});
        // 横倒しでは、見えている幅は元の高さにあたる: 1080 * 480 / 640 = 810。その 2 倍
        QCOMPARE(s.panPart(), QPointF(0.1, 0.1));
    }

    void flipsAsSeen()
    {
        ImageState s;
        s.flip(true);
        QVERIFY(s.flipH() && !s.flipV());
        s.reset();
        s.rotate(-90);
        QCOMPARE(s.rotation(), 270);
        s.flip(true);
        QVERIFY(!s.flipH() && s.flipV());
    }
};

QTEST_APPLESS_MAIN(ImageStateTest)
#include "tst_ImageState.moc"
