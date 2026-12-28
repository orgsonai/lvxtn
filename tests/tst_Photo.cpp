#include "Zip.h"
#include "Exif.h"
#include "ImageState.h"
#include "PhotoEditor.h"

#include <QBuffer>
#include <QFile>
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace {

QImage corners(QSize size = {200, 100})
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    const int w = size.width() / 2, h = size.height() / 2;
    p.fillRect(0, 0, w, h, Qt::red);
    p.fillRect(w, 0, w, h, Qt::green);
    p.fillRect(0, h, w, h, Qt::blue);
    return image;
}

bool near(QColor a, QColor b, int most = 12)
{
    return std::abs(a.red() - b.red()) <= most && std::abs(a.green() - b.green()) <= most && std::abs(a.blue() - b.blue()) <= most;
}

QByteArray bytes(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class PhotoTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString at(const char *name) const { return m_dir->filePath(QString::fromUtf8(name)); }

    std::unique_ptr<PhotoEditor> editor(const QString &path)
    {
        auto e = std::make_unique<PhotoEditor>(at("data"));
        e->open(path);
        [&] { QTRY_VERIFY(e->ready()); }();
        return e;
    }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init()
    {
        QSettings().clear();
        m_dir = std::make_unique<QTemporaryDir>();
    }

    void turnsAndCropsTogether()
    {
        const QImage source = corners();
        PhotoEdit e;
        e.crop = QRectF(0, 0, 0.5, 0.5); // 赤い所だけ
        for (int i = 0; i < 4; ++i) {
            e.turn(1);
            const QImage out = e.render(source);
            QCOMPARE(out.size(), i % 2 ? QSize(100, 50) : QSize(50, 100));
            QCOMPARE(out.pixelColor(3, 3), QColor(Qt::red));
            QCOMPARE(out.pixelColor(out.width() - 3, out.height() - 3), QColor(Qt::red));
        }
        QCOMPARE(e.crop, QRectF(0, 0, 0.5, 0.5));
        QCOMPARE(e.turns, 0);
        e.flip(true);
        e.turn(-1);
        QCOMPARE(e.render(source).pixelColor(3, 3), QColor(Qt::red)); // 切り抜いた所が付いてくる
        e.crop = QRectF(0, 0, 1, 1);
        QVERIFY(e.onlyTurned());
        // 左右を反転してから左へ回す: 左上には、反転後の右上（赤）が来る
        QCOMPARE(e.render(source).pixelColor(3, 3), QColor(Qt::red));
        QCOMPARE(e.render(source).pixelColor(3, 197), QColor(Qt::green));
        QCOMPARE(e.render(source).pixelColor(97, 3), QColor(Qt::blue));
    }

    void sizes()
    {
        PhotoEdit e;
        e.crop = QRectF(0.25, 0, 0.5, 1);
        QCOMPARE(e.output({200, 100}), QSize(100, 100));
        e.longSide = 40;
        QCOMPARE(e.render(corners()).size(), QSize(40, 40));
        e = {};
        e.longSide = 100;
        QCOMPARE(e.output({4000, 3}), QSize(100, 1));
        e.longSide = 0;
        e.crop = QRectF(0.999, 0.999, 0.001, 0.001);
        QCOMPARE(e.output({10, 10}), QSize(1, 1));
    }

    // 傾けても、角に何も無い所ができない
    void tiltLeavesNoGap()
    {
        QImage red(300, 120, QImage::Format_RGB32);
        red.fill(Qt::red);
        for (double angle : {-45.0, -3.2, 0.1, 20.0, 45.0}) {
            PhotoEdit e;
            e.tilt = angle;
            const QImage out = e.render(red);
            QCOMPARE(out.size(), red.size());
            for (const QPoint p : {QPoint(1, 1), QPoint(298, 1), QPoint(1, 118), QPoint(298, 118)})
                QCOMPARE(out.pixelColor(p), QColor(Qt::red));
        }
    }

    void colorMatchesTheScreen()
    {
        QImage grey(4, 4, QImage::Format_RGB32);
        grey.fill(QColor(100, 100, 100));
        ColorState state;
        state.setProperty("brightness", 20);
        state.setProperty("gamma", 30);
        PhotoEdit e;
        e.color = state.values();
        const QVector3D linear = state.matrix().map(QVector3D(100, 100, 100) / 255);
        const int wanted = qRound(std::pow(std::clamp(linear.x(), 0.f, 1.f), float(state.power())) * 255);
        QVERIFY(std::abs(e.render(grey).pixelColor(1, 1).red() - wanted) <= 1);
        // 16 bit の画像は 16 bit のまま
        QCOMPARE(e.render(grey.convertToFormat(QImage::Format_RGBA64)).depth(), 64);
    }

    void newerColorsMatchTheScreen()
    {
        PhotoEdit e;
        e.color = {{"shadows", 80}, {"highlights", -70}, {"blacks", 30}, {"vibrance", 60}, {"cast", -40}};
        // 右は、シェーダーで画面に出した色と同じになると確かめた計算の値
        const std::pair<QColor, QColor> pairs[] = {{QColor(220, 170, 140), QColor(183, 149, 95)}, {QColor(100, 130, 150), QColor(57, 114, 121)}, {QColor(20, 25, 40), QColor(14, 32, 66)}};
        for (const auto &[from, wanted] : pairs) {
            QImage flat(4, 4, QImage::Format_RGB32);
            flat.fill(from);
            const QColor out = e.render(flat).pixelColor(1, 1);
            QVERIFY(std::abs(out.red() - wanted.red()) <= 1 && std::abs(out.green() - wanted.green()) <= 1
                    && std::abs(out.blue() - wanted.blue()) <= 1);
        }
    }

    void marks()
    {
        QImage white(400, 200, QImage::Format_RGB32);
        white.fill(Qt::white);
        for (int y = 0; y < 200; ++y) {
            for (int x = 200; x < 400; ++x)
                white.setPixelColor(x, y, (x + y) % 2 ? Qt::black : Qt::white); // 細かい模様
        }
        PhotoEdit e;
        e.marks = {{PhotoEdit::Mark::Line, {0.1, 0.5}, {0.4, 0.5}, Qt::red, 0.02, {}},
                   {PhotoEdit::Mark::Mosaic, {0.6, 0.2}, {0.9, 0.8}, Qt::red, 0.05, {}},
                   {PhotoEdit::Mark::Text, {0.25, 0.2}, {}, Qt::blue, 0.1, QStringLiteral("■")}};
        const QImage out = e.render(white);
        QCOMPARE(out.pixelColor(100, 100), QColor(Qt::red));
        QCOMPARE(out.pixelColor(100, 110), QColor(Qt::white));
        QVERIFY(near(out.pixelColor(300, 100), QColor(128, 128, 128), 25)); // 模様が読めない
        QCOMPARE(out.pixelColor(300, 101), out.pixelColor(301, 100));
        QVERIFY(!near(out.pixelColor(210, 100), out.pixelColor(211, 100)));
        bool blue = false;
        for (int x = 80; x < 120; ++x)
            blue = blue || out.pixelColor(x, 40).blue() > out.pixelColor(x, 40).red() + 100;
        QVERIFY(blue);

        const QSizeF size(400, 200);
        QCOMPARE(e.markAt({0.2, 0.51}, size, 3), 0);
        QCOMPARE(e.markAt({0.7, 0.5}, size, 3), 1);
        QCOMPARE(e.markAt({0.25, 0.2}, size, 3), 2);
        QCOMPARE(e.markAt({0.5, 0.95}, size, 3), -1);
        QCOMPARE(PhotoEdit::fromJson(e.toJson()), e);
        QCOMPARE(PhotoEdit::fromJson({}), PhotoEdit());
    }

    void cropFrame()
    {
        const QRectF start(0.2, 0.2, 0.4, 0.4);
        using P = PhotoEdit;
        QCOMPARE(P::handleAt(start, {0.2, 0.2}, {0.02, 0.02}), int(P::Left | P::Top));
        QCOMPARE(P::handleAt(start, {0.6, 0.4}, {0.02, 0.02}), int(P::Right));
        QCOMPARE(P::handleAt(start, {0.4, 0.4}, {0.02, 0.02}), int(P::Inside));
        QCOMPARE(P::handleAt(start, {0.9, 0.9}, {0.02, 0.02}), int(P::New));
        QCOMPARE(P::dragCrop(start, P::Inside, {0.3, 0.3}, {0.9, 0.0}, 0), QRectF(0.6, 0, 0.4, 0.4));
        // どの枠をどこへ引いても、絵の中に収まり、比率が保たれる
        for (int handle : {1, 2, 4, 8, 5, 6, 9, 10, 16}) {
            for (double ratio : {0.0, 0.5, 1.0, 1.7}) {
                for (double x = -0.5; x <= 1.5; x += 0.13) {
                    for (double y = -0.5; y <= 1.5; y += 0.17) {
                        const QRectF from = ratio > 0 ? P::fitRatio(start, ratio) : start;
                        const QRectF r = P::dragCrop(from, handle, {0.55, 0.45}, {x, y}, ratio);
                        const bool fine = r.left() >= -1e-9 && r.top() >= -1e-9 && r.right() <= 1 + 1e-9 && r.bottom() <= 1 + 1e-9
                            && r.width() > 0.001 && r.height() > 0.001
                            && (ratio == 0 || std::abs(r.width() / r.height() - ratio) < 1e-6);
                        QVERIFY2(fine, qPrintable(QStringLiteral("%1 %2 (%3,%4) → %5 %6 %7 %8").arg(handle).arg(ratio).arg(x).arg(y)
                                                      .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
                    }
                }
            }
        }
    }

    // 見ている向きのまま、編集が始まる
    void startsFromTheView()
    {
        const QString path = at("a.png");
        QVERIFY(corners().save(path));
        for (int turns = 0; turns < 4; ++turns) {
            for (bool flip : {false, true}) {
                ImageState look;
                look.setView({200, 200});
                look.setContent({200, 100});
                look.rotate(90 * turns);
                if (flip)
                    look.flip(true);
                PhotoEditor e(at("data"));
                e.open(path, look.rotation(), look.flipH(), look.flipV());
                QTRY_VERIFY(e.ready());
                QImage out = e.edit().render(corners());
                out.setColorSpace({}); // 比べるのは点の色だけ
                QImage wanted = corners().transformed(QTransform().rotate(90 * turns));
                if (flip)
                    wanted = wanted.transformed(QTransform().scale(-1, 1));
                QVERIFY2(out.convertToFormat(QImage::Format_RGB32) == wanted.convertToFormat(QImage::Format_RGB32),
                         qPrintable(QStringLiteral("%1 回・反転 %2 → %3 %4 %5").arg(turns).arg(flip).arg(e.edit().turns).arg(e.edit().flipH).arg(e.edit().flipV)));
            }
        }
    }

    void undoAndRemember()
    {
        const QString path = at("a.png");
        QVERIFY(corners().save(path));
        {
            auto e = editor(path);
            for (int i = 1; i <= 5; ++i)
                e->setTilt(i); // 続けて動かした分は 1 回
            e->turn(1);
            e->press({0.1, 0.1}, {400, 800});
            e->drag({0.5, 0.5});
            e->drag({0.6, 0.5});
            e->release();
            QCOMPARE(e->edit().crop, QRectF(0.1, 0.1, 0.5, 0.4));
            e->undo();
            QCOMPARE(e->edit().crop, QRectF(0, 0, 1, 1));
            e->undo();
            QCOMPARE(e->tilt(), 5.0);
            e->undo();
            QVERIFY(e->untouched());
            QVERIFY(!e->canUndo());
            e->redo();
            e->redo();
            e->redo();
            QVERIFY(!e->canRedo());
            e->tint()->setProperty("contrast", 30);
            e->undo();
            QCOMPARE(e->tint()->property("contrast").toDouble(), 0.0);
        }
        auto again = editor(path); // 閉じて開いても続きから
        QCOMPARE(again->edit().crop, QRectF(0.1, 0.1, 0.5, 0.4));
        QCOMPARE(again->tilt(), 5.0);
        again->reset();
        again.reset();
        QVERIFY(editor(path)->untouched());
    }

    void placesMarks()
    {
        const QString path = at("a.png");
        QVERIFY(corners().save(path));
        auto e = editor(path);
        const QSizeF shown(1000, 500);
        e->setTool(QStringLiteral("arrow"));
        e->press({0.2, 0.2}, shown);
        e->release(); // 押しただけでは置かない
        QVERIFY(e->untouched());
        e->press({0.2, 0.2}, shown);
        e->drag({0.5, 0.5});
        e->release();
        QCOMPARE(e->pickedKind(), QStringLiteral("arrow"));
        e->press({0.5, 0.5}, shown); // 先をつかんで伸ばす
        e->drag({0.8, 0.5});
        e->release();
        QCOMPARE(e->edit().marks.size(), 1);
        QCOMPARE(e->edit().marks[0].a, QPointF(0.2, 0.2));
        QCOMPARE(e->edit().marks[0].b, QPointF(0.8, 0.5));
        e->setPen(Qt::blue);
        QCOMPARE(e->edit().marks[0].color, QColor(Qt::blue));

        QSignalSpy placed(e.get(), &PhotoEditor::textPlaced);
        e->setTool(QStringLiteral("text"));
        e->press({0.5, 0.9}, shown);
        e->release();
        QCOMPARE(placed.size(), 1);
        e->setText(QStringLiteral("港"));
        QCOMPARE(e->edit().marks[1].text, QStringLiteral("港"));
        e->removePicked();
        QCOMPARE(e->edit().marks.size(), 1);

        e->setTool(QStringLiteral("mosaic"));
        e->press({0.6, 0.6}, shown);
        e->drag({0.7, 0.9});
        e->release();
        e->press({0.7, 0.9}, shown); // 角をつかんで広げる
        e->drag({0.9, 1.0});
        e->release();
        QCOMPARE(PhotoEdit::bounds(e->edit().marks[1], shown), QRectF(QPointF(0.6, 0.6), QPointF(0.9, 1.0)));
    }

    void savesBesideAndOver()
    {
        const QString path = at("海.jpg");
        QVERIFY(corners({400, 200}).save(path, "JPEG", 95));
        const QByteArray original = bytes(path);
        auto e = editor(path);
        QSignalSpy saved(e.get(), &PhotoEditor::saved);
        QSignalSpy failed(e.get(), &PhotoEditor::failed);
        e->press({1.0, 1.0}, {400, 200}); // 右下の角を引く
        e->drag({0.5, 0.5});
        e->release();
        e->save(e->saveOptions());
        QTRY_COMPARE(saved.size(), 1);
        QCOMPARE(saved[0][0].toString(), at("海 編集.jpg"));
        QCOMPARE(QImage(at("海 編集.jpg")).size(), QSize(200, 100));
        QCOMPARE(bytes(path), original); // 元には触らない
        e->save(e->saveOptions());
        QTRY_COMPARE(saved.size(), 2);
        QCOMPARE(saved[1][0].toString(), at("海 編集 (2).jpg"));

        // 上書き → もう一度広げて上書き。元の画像から描き直すので、切り落とした所が戻る
        e->overwrite(e->saveOptions());
        QTRY_COMPARE(saved.size(), 3);
        QCOMPARE(QImage(path).size(), QSize(200, 100));
        QVERIFY(e->overwritten());
        e = editor(path);
        QVERIFY(e->overwritten());
        QCOMPARE(e->edit().crop, QRectF(0, 0, 0.5, 0.5));
        QSignalSpy more(e.get(), &PhotoEditor::saved);
        e->clearCrop();
        e->turn(1);
        e->overwrite(e->saveOptions());
        QTRY_COMPARE(more.size(), 1);
        // 切り抜きが無くなり、回しただけ。JPEG は向きの情報だけを書くので、中の絵は元のまま
        QImageReader turned(path);
        QCOMPARE(turned.size(), QSize(400, 200));
        QCOMPARE(turned.transformation(), QImageIOHandler::TransformationRotate90);
        e->restoreOriginal();
        QCOMPARE(bytes(path), original);
        QVERIFY(!e->overwritten());
        QVERIFY(e->untouched());

        // ほかのアプリで書き換えられたら、前の記録は使わない
        e->turn(1);
        e.reset();
        QVERIFY(corners({100, 100}).save(path, "JPEG", 90));
        QVERIFY(editor(path)->untouched());
        QCOMPARE(failed.size(), 0);
    }

    // ZIP の中の画像: ZIP は変えず、隣に作る。記録は残り、上書きはできない
    void editsInABook()
    {
        QTemporaryDir dir;
        QImage image(80, 60, QImage::Format_RGB32);
        image.fill(Qt::red);
        QByteArray bytes;
        QBuffer buffer(&bytes);
        QVERIFY(buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG"));
        const QString book = dir.filePath("巻1.zip");
        QVERIFY(writeZip(book, {{"01/003.png", bytes}}));
        const QString path = book + "/01/003.png";
        PhotoEditor editor(dir.filePath("記録"));
        QSignalSpy saved(&editor, &PhotoEditor::saved);
        editor.open(path);
        QTRY_VERIFY(editor.ready());
        QVERIFY(!editor.canOverwrite());
        editor.turn(1);
        editor.save({});
        QTRY_COMPARE(saved.count(), 1);
        const QString made = saved.first().first().toString();
        QCOMPARE(made, dir.filePath("巻1 003 編集.png"));
        QCOMPARE(QImage(made).size(), QSize(60, 80));
        editor.close();
        editor.open(path); // 続きから
        QTRY_VERIFY(editor.ready());
        QCOMPARE(editor.edit().turns, 1);
    }

    void refusesSafely()
    {
        QFile broken(at("壊.jpg"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("\xff\xd8 not a picture");
        broken.close();
        PhotoEditor e(at("data"));
        QSignalSpy failed(&e, &PhotoEditor::failed);
        e.open(broken.fileName());
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(e.path().isEmpty());
        // 控えを取れない時は上書きしない
        const QString path = at("a.png");
        QVERIFY(corners().save(path));
        const QByteArray original = bytes(path);
        QFile wall(at("wall"));
        QVERIFY(wall.open(QIODevice::WriteOnly));
        PhotoEditor blocked(at("wall"));
        QSignalSpy no(&blocked, &PhotoEditor::failed);
        blocked.open(path);
        QTRY_VERIFY(blocked.ready());
        blocked.turn(1);
        blocked.overwrite({});
        QTRY_COMPARE(no.size(), 1);
        QCOMPARE(bytes(path), original);
    }
};

QTEST_MAIN(PhotoTest)
#include "tst_Photo.moc"
