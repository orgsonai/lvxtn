#include "PhotoBatch.h"
#include "Zip.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

class PhotoBatchTest : public QObject
{
    Q_OBJECT

    static void make(const QString &path, QSize size, QColor color)
    {
        QImage image(size, QImage::Format_RGB32);
        image.fill(color);
        QVERIFY(image.save(path));
    }

private slots:
    void sameEditForMany()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("出口"));
        QStringList files;
        for (int i = 0; i < 12; ++i) {
            files << dir.filePath(QStringLiteral("%1.%2").arg(i).arg(i % 2 ? "png" : "jpg"));
            make(files.last(), QSize(400, 200 + i), QColor(20 * i, 0, 0));
        }
        QFile broken(dir.filePath("壊れ.jpg"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("画像ではない");
        broken.close();
        files << broken.fileName();

        PhotoEdit edit;
        edit.turns = 1;
        edit.crop = QRectF(0, 0, 0.5, 1);
        edit.color = {{QStringLiteral("brightness"), 100}};
        PhotoBatch batch;
        QSignalSpy finished(&batch, &PhotoBatch::finished);
        QVERIFY(batch.start(files, edit.toJson(), {"turn", "crop"}, {{"format", "png"}, {"longSide", 100}}));
        QVERIFY(!batch.start(files, {}, {}, {})); // 終わるまで次は始めない
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0], (QVariantList{12, 1}));
        QVERIFY(batch.problems().first().startsWith("壊れ.jpg"));
        const QImage made(dir.filePath("4 編集.png"));
        QCOMPARE(made.size(), QSize(25, 100)); // 204×400 の左半分を、長い辺 100 に
        QVERIFY(std::abs(made.pixelColor(5, 5).red() - 80) < 4); // 使わないと決めた色は変わらない
        QCOMPARE(QImage(files[4]).size(), QSize(400, 204)); // 元はそのまま

        // 別のフォルダへは、元の名前のまま。もう一度出しても、前のものを消さない
        for (int i = 0; i < 2; ++i) {
            QVERIFY(batch.start({files[0], files[1]}, {}, {}, {{"format", "png"}}, QUrl::fromLocalFile(dir.filePath("出口"))));
            QTRY_VERIFY(!batch.running());
        }
        QCOMPARE(QDir(dir.filePath("出口")).entryList(QDir::Files), (QStringList{"0 (2).png", "0.png", "1 (2).png", "1.png"}));
    }

    // 拡張子だけが違う 2 枚は、同じ名前になりうる
    void namesDoNotCollide()
    {
        QTemporaryDir dir;
        make(dir.filePath("海.jpg"), QSize(50, 50), Qt::red);
        make(dir.filePath("海.png"), QSize(50, 50), Qt::blue);
        PhotoBatch batch;
        QVERIFY(batch.start({dir.filePath("海.jpg"), dir.filePath("海.png")}, {}, {}, {{"format", "webp"}}));
        QTRY_VERIFY(!batch.running());
        QCOMPARE(batch.problems(), QStringList());
        QVERIFY(QFile::exists(dir.filePath("海 編集.webp")) && QFile::exists(dir.filePath("海 編集 (2).webp")));
    }

    // ZIP の中の画像は、ZIP の隣のフォルダへ。章が違う同じ名前も、並び順のまま残る
    void picturesInABook()
    {
        QTemporaryDir dir;
        const auto png = [](QColor color) {
            QImage image(40, 60, QImage::Format_RGB32);
            image.fill(color);
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "PNG");
            return bytes;
        };
        const QString book = dir.filePath("巻1.cbz");
        QVERIFY(writeZip(book, {{"01/1.png", png(Qt::red)}, {"02/1.png", png(Qt::blue)}}));
        QFile before(book);
        QVERIFY(before.open(QIODevice::ReadOnly));
        const QByteArray whole = before.readAll();
        PhotoEdit edit;
        edit.turns = 1;
        PhotoBatch batch;
        QVERIFY(batch.start({book + "/01/1.png", book + "/02/1.png"}, edit.toJson(), {"turn"}, {}));
        QTRY_VERIFY(!batch.running());
        QCOMPARE(batch.problems(), QStringList());
        const QDir out(dir.filePath("巻1 編集"));
        QCOMPARE(out.entryList(QDir::Files), (QStringList{"01 1.png", "02 1.png"}));
        const QImage made(out.filePath("02 1.png"));
        QCOMPARE(made.size(), QSize(60, 40));
        QCOMPARE(made.pixelColor(5, 5), QColor(Qt::blue));
        before.seek(0);
        QCOMPARE(before.readAll(), whole); // ZIP は変わらない
    }

    void stops()
    {
        QTemporaryDir dir;
        QStringList files;
        for (int i = 0; i < 40; ++i) {
            files << dir.filePath(QStringLiteral("%1.png").arg(i));
            make(files.last(), QSize(1200, 900), QColor(i, 0, 0));
        }
        PhotoBatch batch;
        QSignalSpy finished(&batch, &PhotoBatch::finished);
        QVERIFY(batch.start(files, {}, {}, {{"format", "webp"}, {"longSide", 1000}}));
        QTRY_VERIFY(batch.done() > 0);
        batch.stop();
        QVERIFY(!batch.running());
        QTest::qWait(200);
        QCOMPARE(finished.count(), 0);
        for (const QString &name : QDir(dir.path()).entryList({"*.webp*"}))
            QVERIFY2(!QImage(dir.filePath(name)).isNull(), qPrintable(name)); // 書きかけが残らない
        // 止めた後に、すぐ次を始められる
        QVERIFY(batch.start({files[0]}, {}, {}, {{"format", "png"}}));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0], (QVariantList{1, 0}));
    }
};

QTEST_GUILESS_MAIN(PhotoBatchTest)
#include "tst_PhotoBatch.moc"
