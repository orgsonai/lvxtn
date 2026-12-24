#include "ViewTransform.h"

#include <QTest>

namespace {

bool near(QPointF a, QPointF b)
{
    return qAbs(a.x() - b.x()) < 1e-9 && qAbs(a.y() - b.y()) < 1e-9;
}

} // namespace

class ViewTransformTest : public QObject
{
    Q_OBJECT

private slots:
    // 4:3 の DVD を 16:9 の窓に出すと、左右に 240 px ずつ黒い帯ができる
    void blackBarsAreOutside()
    {
        const ViewTransform t;
        const QSizeF view(1920, 1080);
        const QSizeF dvd(640, 480);
        QVERIFY(!t.toSource({200, 500}, view, dvd));
        QVERIFY(near(*t.toSource({240, 0}, view, dvd), {0, 0}));
        QVERIFY(near(*t.toSource({960, 540}, view, dvd), {0.5, 0.5}));
        QVERIFY(near(*t.toSource({1680, 1080}, view, dvd), {1, 1}));
    }

    void rotationIsClockwise()
    {
        ViewTransform t;
        t.rotation = 90;
        // 左上にあったものは右上へ行く
        QVERIFY(near(t.toView({0, 0}, {480, 640}, {640, 480}), {480, 0}));
    }

    void flipMirrors()
    {
        ViewTransform t;
        t.flipH = true;
        QVERIFY(near(*t.toSource({160, 240}, {640, 480}, {640, 480}), {0.75, 0.5}));
    }

    void everythingComesBack()
    {
        const QSizeF view(1200, 700);
        const QSizeF content(720, 405);
        const QPointF source(0.3, 0.8);
        for (int rotation : {0, 90, 180, 270}) {
            for (int flips = 0; flips < 4; ++flips) {
                ViewTransform t;
                t.zoom = 1.7;
                t.pan = {35, -20};
                t.rotation = rotation;
                t.flipH = flips & 1;
                t.flipV = flips & 2;
                const auto back = t.toSource(t.toView(source, view, content), view, content);
                QVERIFY(back.has_value());
                QVERIFY(near(*back, source));
            }
        }
    }

    void zoomKeepsThePointedPlace()
    {
        const QSizeF view(1280, 720);
        const QSizeF content(1920, 1080);
        const QPointF pointer(400, 300);
        ViewTransform t;
        t.pan = {10, 5};
        const auto before = t.toSource(pointer, view, content);
        const auto after = t.zoomedAt(pointer, view, 2.5).toSource(pointer, view, content);
        QVERIFY(before && after);
        QVERIFY(near(*before, *after));
    }

    void nothingLoaded()
    {
        QVERIFY(!ViewTransform().toSource({10, 10}, {100, 100}, {0, 0}));
    }
};

QTEST_APPLESS_MAIN(ViewTransformTest)
#include "tst_ViewTransform.moc"
