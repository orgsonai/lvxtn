#include "Exif.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QTest>

namespace {

// 向き・日時・位置・メーカー独自・小さな見本の入った撮影情報
QByteArray sample(bool little, int orientation)
{
    QByteArray t;
    const auto w16 = [&](quint32 v) { t += little ? QByteArray() + char(v) + char(v >> 8) : QByteArray() + char(v >> 8) + char(v); };
    const auto w32 = [&](quint32 v) { little ? (w16(v & 0xffff), w16(v >> 16)) : (w16(v >> 16), w16(v & 0xffff)); };
    const auto entry = [&](int tag, int type, int count, quint32 value, bool small = false) {
        w16(quint32(tag)); w16(quint32(type)); w32(quint32(count));
        if (small) { w16(value); w16(0); } else { w32(value); }
    };
    t = little ? "II" : "MM"; w16(42); w32(8);
    // 0: 4 項目（8〜62）
    w16(4);
    entry(0x0112, 3, 1, quint32(orientation), true);
    entry(0x0132, 2, 20, 200);  // 日時
    entry(0x8769, 4, 1, 100);   // Exif
    entry(0x8825, 4, 1, 150);   // GPS
    w32(230);                   // 見本の表
    t.resize(100, '\0');
    w16(2);
    entry(0x927c, 7, 8, 260);   // メーカー独自
    entry(0xa002, 3, 1, 4000, true);
    w32(0);
    t.resize(150, '\0');
    w16(1);
    entry(0x0002, 5, 3, 270);   // 緯度
    w32(0);
    t.resize(200, '\0');
    t += QByteArray("2026:12:25 01:23:45\0", 20);
    t.resize(230, '\0');
    w16(1);                     // 見本
    entry(0x0201, 4, 1, 300);
    w32(0);
    t.resize(230, '\0');
    w16(2);
    entry(0x0201, 4, 1, 300);
    entry(0x0202, 4, 1, 9);
    // 230 + 2 + 24 = 256
    w32(0);
    t.resize(260, '\0');
    t += "MAKERXYZ";
    t.resize(270, '\0');
    t += "LATITUDELATITUDELATITUDE";
    t.resize(300, '\0');
    t += "THUMBNAIL";
    return t;
}

// 左上が赤、右上が緑、左下が青
QImage picture()
{
    QImage image(64, 32, QImage::Format_RGB32);
    image.fill(Qt::white);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 32; ++x) {
            image.setPixelColor(x, y, Qt::red);
            image.setPixelColor(x + 32, y, Qt::green);
            image.setPixelColor(x, y + 16, Qt::blue);
        }
    }
    return image;
}

QByteArray encode(const QImage &image, const char *format)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format, 100);
    return bytes;
}

QImage seen(QByteArray bytes)
{
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    return reader.read();
}

QByteArray scan(const QByteArray &jpeg) // 絵そのものの部分
{
    return jpeg.mid(jpeg.lastIndexOf(QByteArray("\xff\xda")));
}

bool close(const QImage &a, const QImage &b)
{
    if (a.size() != b.size())
        return false;
    for (const QPoint p : {QPoint(5, 5), QPoint(a.width() - 6, 5), QPoint(5, a.height() - 6), QPoint(a.width() - 6, a.height() - 6)}) {
        const QColor x = a.pixelColor(p), y = b.pixelColor(p);
        if (std::abs(x.red() - y.red()) + std::abs(x.green() - y.green()) + std::abs(x.blue() - y.blue()) > 60)
            return false;
    }
    return true;
}

} // namespace

class ExifTest : public QObject
{
    Q_OBJECT

private slots:
    void reads()
    {
        for (bool little : {true, false}) {
            const QByteArray tiff = sample(little, 6);
            QCOMPARE(Exif::orientation(tiff), 6);
            QCOMPARE(Exif::read(Exif::insert(encode(picture(), "jpeg"), tiff)), tiff);
            const QByteArray png = Exif::insert(encode(picture(), "png"), tiff);
            QCOMPARE(Exif::read(png), tiff);
            QCOMPARE(seen(png).isNull(), false); // 足しても壊れない（検査の数も合う）
        }
        QCOMPARE(Exif::orientation("こわれ"), 1);
        QVERIFY(Exif::read("\xff\xd8\xff").isEmpty());
        for (qsizetype cut = 0; cut < 320; cut += 7) // 途中で切れていても落ちない
            Exif::forNewPicture(sample(true, 3).left(cut), Exif::Keep::NoPlace, {10, 10});
    }

    void hidesWhatWasEdited()
    {
        for (bool little : {true, false}) {
            const QByteArray all = Exif::forNewPicture(sample(little, 6), Exif::Keep::All, {120, 80});
            QCOMPARE(Exif::orientation(all), 1); // 絵の側で直した
            QVERIFY(all.contains("2026:12:25"));
            QVERIFY(all.contains("LATITUDE"));
            QVERIFY(!all.contains("THUMBNAIL"));
            QVERIFY(!all.contains("MAKER"));
            const QByteArray some = Exif::forNewPicture(sample(little, 6), Exif::Keep::NoPlace, {120, 80});
            QVERIFY(some.contains("2026:12:25"));
            QVERIFY(!some.contains("LATITUDE"));
            QVERIFY(Exif::forNewPicture(sample(little, 6), Exif::Keep::None, {120, 80}).isEmpty());
        }
    }

    void turnsWithoutLoss_data()
    {
        QTest::addColumn<int>("orientation");
        for (int i = 0; i <= 8; ++i) // 0 は、撮影情報の無い JPEG
            QTest::addRow("%d", i) << i;
    }
    void turnsWithoutLoss()
    {
        QFETCH(int, orientation);
        const QByteArray plain = encode(picture(), "jpeg");
        const QByteArray file = orientation ? Exif::insert(plain, sample(orientation % 2, orientation)) : plain;
        const QImage before = seen(file);
        for (int turns = 0; turns < 4; ++turns) {
            for (int flips = 0; flips < 4; ++flips) {
                const QByteArray out = Exif::turnJpeg(file, turns, flips & 1, flips & 2, Exif::Keep::All);
                QCOMPARE(scan(out), scan(file));
                const QImage wanted = before.transformed(QTransform().rotate(90 * turns))
                                          .transformed(QTransform().scale(flips & 1 ? -1 : 1, flips & 2 ? -1 : 1));
                QVERIFY2(close(seen(out), wanted), qPrintable(QStringLiteral("%1 %2").arg(turns).arg(flips)));
                QCOMPARE(out.contains("LATITUDE"), orientation > 0);
            }
        }
        const QByteArray some = Exif::turnJpeg(file, 1, false, false, Exif::Keep::NoPlace);
        QVERIFY(!some.contains("LATITUDE"));
        QCOMPARE(some.contains("2026:12:25"), orientation > 0);
        const QByteArray none = Exif::turnJpeg(file, 1, false, false, Exif::Keep::None);
        QVERIFY(!none.contains("2026:12:25"));
        QVERIFY(close(seen(none), seen(some)));
        QVERIFY(Exif::turnJpeg(encode(picture(), "png"), 1, false, false, Exif::Keep::All).isEmpty());
    }
};

QTEST_GUILESS_MAIN(ExifTest)
#include "tst_Exif.moc"
