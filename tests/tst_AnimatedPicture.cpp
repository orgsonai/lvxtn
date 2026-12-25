#include "AnimatedPicture.h"
#include "Zip.h"

#include <QBuffer>
#include <QDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

class AnimatedPictureTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QUrl url(const QString &name) const { return QUrl::fromLocalFile(m_dir.filePath(name)); }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        for (const char *name : {"動く.gif", "一枚.gif"}) {
            const bool one = QByteArray(name).startsWith("一");
            QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
                                       {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                        QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=64x48:r=20"),
                                        QStringLiteral("-frames:v"), one ? QStringLiteral("1") : QStringLiteral("8"),
                                        m_dir.filePath(QString::fromUtf8(name))}),
                     0);
        }
    }

    // ZIP の中でも、同じように動く
    void movesInABook()
    {
        const QString apng = m_dir.filePath(QStringLiteral("動く.png"));
        const QString still = m_dir.filePath(QStringLiteral("一枚.png"));
        const QString webp = m_dir.filePath(QStringLiteral("動く.webp"));
        const QString stillWebp = m_dir.filePath(QStringLiteral("一枚.webp"));
        const QStringList from{"-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=64x48:r=20", "-frames:v"};
        QCOMPARE(QProcess::execute("ffmpeg", from + QStringList{"5", "-f", "apng", apng}), 0);
        QCOMPARE(QProcess::execute("ffmpeg", from + QStringList{"1", still}), 0);
        QCOMPARE(QProcess::execute("ffmpeg", from + QStringList{"5", "-c:v", "libwebp_anim", webp}), 0);
        QCOMPARE(QProcess::execute("ffmpeg", from + QStringList{"1", stillWebp}), 0);
        const auto bytes = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const QString book = m_dir.filePath(QStringLiteral("本.cbz"));
        QVERIFY(writeZip(book, {{"a.gif", bytes(m_dir.filePath("動く.gif"))}, {"b.gif", bytes(m_dir.filePath("一枚.gif"))},
                                {"c.png", bytes(apng)}, {"d.png", bytes(still)}, {"e.webp", bytes(webp)}, {"f.webp", bytes(stillWebp)}}));
        const auto inside = [&](const char *name) { return QUrl::fromLocalFile(book + '/' + QLatin1String(name)); };
        for (const char *name : {"b.gif", "d.png", "f.webp"})
            QVERIFY2(!AnimatedPicture::moves(inside(name)), name);
        for (const auto &[name, file] : {std::pair("a.gif", "動く.gif"), std::pair("c.png", "動く.png"), std::pair("e.webp", "動く.webp")}) {
            AnimatedPicture plain; // ふつうのファイルで開いた時と同じになる
            plain.setSource(url(QString::fromUtf8(file)));
            plain.step(-1);
            QVERIFY(plain.frame() > 0);
            QVERIFY2(AnimatedPicture::moves(inside(name)), name);
            AnimatedPicture p;
            QSignalSpy ready(&p, &AnimatedPicture::ready);
            p.setSource(inside(name));
            QCOMPARE(ready.count(), 1);
            QCOMPARE(ready.first().first().toSize(), QSize(64, 48));
            QVERIFY(p.playing());
            p.step(-1); // 最後のコマ
            QCOMPARE(p.frame(), plain.frame());
        }
    }

    // 部分だけの上書き・透明に戻す・前の絵に戻す・重ねる、のある動く PNG を、FFmpeg の読んだ絵と比べる
    void movingPng_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("format");
        QTest::newRow("普通") << "testsrc2=s=64x48:r=20" << "rgb24";
        QTest::newRow("透明") << "testsrc2=s=64x48:r=20,format=rgba,geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='if(lt(mod(X+N*6,32),16),4*X,0)'" << "rgba";
        QTest::newRow("色の表") << "testsrc2=s=64x48:r=20" << "pal8";
    }
    void movingPng()
    {
        QFETCH(QString, source);
        QFETCH(QString, format);
        const auto run = [](const QStringList &arguments) {
            return QProcess::execute(QStringLiteral("ffmpeg"), QStringList{"-nostdin", "-v", "error", "-y"} + arguments);
        };
        const QString file = m_dir.filePath(QStringLiteral("動く %1.png").arg(format));
        QCOMPARE(run({"-f", "lavfi", "-i", source, "-frames:v", "6", "-pix_fmt", format, "-plays", "0", "-f", "apng", file}), 0);
        QVERIFY(QDir(m_dir.path()).mkpath(format));
        QCOMPARE(run({"-f", "apng", "-i", file, "-pix_fmt", "rgba", m_dir.filePath(format + "/%d.png")}), 0);

        QVERIFY(AnimatedPicture::moves(QUrl::fromLocalFile(file)));
        QVERIFY(!AnimatedPicture::moves(QUrl::fromLocalFile(m_dir.filePath(format + "/1.png"))));
        AnimatedPicture p;
        p.setSource(QUrl::fromLocalFile(file));
        p.setPlaying(false);
        QCOMPARE(p.frameCount(), 6);
        while (p.frame() != 0)
            p.step(-1);
        for (int i = 0; i < 6; ++i, p.step(1)) {
            const QImage wanted = QImage(m_dir.filePath(QStringLiteral("%1/%2.png").arg(format).arg(i + 1))).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            const QImage got = p.image().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QCOMPARE(got.size(), wanted.size());
            int most = 0;
            for (int y = 0; y < got.height(); ++y) {
                for (int x = 0; x < got.width(); ++x) {
                    const QRgb a = got.pixel(x, y), b = wanted.pixel(x, y);
                    most = std::max({most, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                                     std::abs(qBlue(a) - qBlue(b)), std::abs(qAlpha(a) - qAlpha(b))});
                }
            }
            QVERIFY2(most <= 2, qPrintable(QStringLiteral("%1 コマ目の違い %2").arg(i).arg(most)));
        }

        // 途中で切れたり、壊れたりしていても、落ちない
        QFile whole(file);
        QVERIFY(whole.open(QIODevice::ReadOnly));
        const QByteArray bytes = whole.readAll();
        for (int i = 0; i < 400; ++i) {
            QByteArray wrong = i % 2 ? bytes.left(bytes.size() * i / 400) : bytes;
            if (!wrong.isEmpty() && i % 2 == 0)
                wrong[qsizetype(i) * 7919 % wrong.size()] = char(i * 31 + 255);
            QFile out(m_dir.filePath(QStringLiteral("壊れ.png")));
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(wrong);
            out.close();
            Apng png(out.fileName());
            QImage image;
            int delay = 0;
            int read = 0;
            while (png.read(&image, &delay))
                ++read;
            QVERIFY(read <= 6);
        }
    }

    // 書き出す側がまず使わない組み合わせを、手で作って確かめる
    void disposeAndBlend()
    {
        // 4×1。1: 全部赤 / 2: 左 2 つを青（前の絵に戻す） / 3: 右 2 つを半透明の緑で重ねる（透明に戻す） / 4: 左端を白
        const QString file = m_dir.filePath(QStringLiteral("手作り.png"));
        const auto part = [](int w, QColor color) {
            QImage image(w, 1, QImage::Format_ARGB32);
            image.fill(color);
            QByteArray png;
            QBuffer buffer(&png);
            image.save(&buffer, "PNG");
            const qsizetype at = png.indexOf("IDAT");
            return png.mid(at + 4, qFromBigEndian<quint32>(png.constData() + at - 4));
        };
        const auto n = [](quint32 v, int size = 4) {
            QByteArray b(4, 0);
            qToBigEndian(v, b.data());
            return b.right(size);
        };
        QByteArray out("\x89PNG\r\n\x1a\n", 8);
        const auto add = [&](const QByteArray &type, const QByteArray &data) { out += n(quint32(data.size())) + type + data + n(0); };
        int order = 0;
        const auto control = [&](int x, int w, int dispose, int blend) {
            add("fcTL", n(order++) + n(w) + n(1) + n(x) + n(0) + n(1, 2) + n(20, 2) + n(dispose, 1) + n(blend, 1));
        };
        add("IHDR", n(4) + n(1) + QByteArray("\x08\x06\x00\x00\x00", 5));
        add("acTL", n(4) + n(0));
        control(0, 4, 0, 0);
        add("IDAT", part(4, Qt::red));
        control(0, 2, 2, 0);
        add("fdAT", n(order++) + part(2, Qt::blue));
        control(2, 2, 1, 1);
        add("fdAT", n(order++) + part(2, QColor(0, 255, 0, 128)));
        control(0, 1, 0, 0);
        add("fdAT", n(order++) + part(1, Qt::white));
        add("IEND", {});
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(out);
        f.close();

        Apng png(file);
        QCOMPARE(png.count(), 4);
        QStringList seen;
        QImage image;
        int delay = 0;
        while (png.read(&image, &delay)) {
            QString row;
            for (int x = 0; x < 4; ++x)
                row += QString::number(image.pixelColor(x, 0).rgba(), 16) + QLatin1Char(' ');
            seen << row.trimmed();
        }
        QCOMPARE(delay, 50);
        QCOMPARE(seen, (QStringList{"ffff0000 ffff0000 ffff0000 ffff0000", "ff0000ff ff0000ff ffff0000 ffff0000",
                                    "ffff0000 ffff0000 ff7f8000 ff7f8000", "ffffffff ffff0000 0 0"}));
    }

    void stepsBothWays()
    {
        QVERIFY(AnimatedPicture::moves(url(QStringLiteral("動く.gif"))));
        QVERIFY(!AnimatedPicture::moves(url(QStringLiteral("一枚.gif"))));
        QVERIFY(!AnimatedPicture::moves(url(QStringLiteral("無い.gif"))));

        AnimatedPicture p;
        QSignalSpy ready(&p, &AnimatedPicture::ready);
        p.setSource(url(QStringLiteral("動く.gif")));
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.first().first().toSize(), QSize(64, 48));
        QCOMPARE(p.frameCount(), 8);
        QVERIFY(p.playing());
        QTRY_VERIFY(p.frame() > 1); // 自分で進む

        p.setPlaying(false);
        while (p.frame() != 0)
            p.step(-1);
        QList<QImage> images{p.image()};
        for (int i = 1; i < 8; ++i) {
            p.step(1);
            images << p.image();
            QCOMPARE(p.frame(), i);
        }
        QVERIFY(images[0] != images[7]);
        p.step(1); // 終わりの次は頭
        QCOMPARE(p.frame(), 0);
        p.step(-1);
        QCOMPARE(p.frame(), 7);
        for (int i = 6; i >= 0; --i) { // 戻っても、進んだ時と同じ絵
            p.step(-1);
            QCOMPARE(p.image(), images[i]);
        }
        QVERIFY(!p.playing());

        // 頭からいきなり最後へ戻る時は、覚えていないので読んで作る
        AnimatedPicture fresh;
        fresh.setSource(url(QStringLiteral("動く.gif")));
        fresh.step(-1);
        QCOMPARE(fresh.image(), images[7]);
    }
};

QTEST_MAIN(AnimatedPictureTest)
#include "tst_AnimatedPicture.moc"
