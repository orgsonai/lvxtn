#include "Book.h"
#include "FolderModel.h"
#include "PictureCache.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace {

// 10.png・2.png（縮めずに入れたもの）・1.png・番外/空.png と、Shift_JIS の名前の 表紙/絵.png。
// ほかに、開かないもの: 読んで.txt・../外.png・__MACOSX/1.png
const char *const kBook =
    "UEsDBBQAAAAIAAAAIVxfjApuRQAAAEkAAAAGAAAAMTAucG5n6wzwc+flkuJiYGDg9fRwCQLSLEDMxsEEJLOjVygBKQFPF8eQijnJ"
    "CQk/+ls0njAw9LwWf6n83osTKMfg6ernss4poQkAUEsDBBQAAAAAAAAAIVykwApXSAAAAEgAAAAFAAAAMi5wbmeJUE5HDQoaCgAA"
    "AA1JSERSAAAABAAAAAYIAgAAAGtbqCIAAAAPSURBVHicY2D4z4BAlHIApNMX6Zrmj4sAAAAASUVORK5CYIJQSwMEFAAAAAgAAAAh"
    "XNQadxFFAAAASQAAAAUAAAAxLnBuZ+sM8HPn5ZLiYmBg4PX0cAkC0ixAzMbBBCSzo1coASkBTxfHkIo5yT/OH2Bw55lSxLBnt/hL"
    "DXWDI0A5Bk9XP5d1TglNAFBLAwQUAAAICAAAACFcMmhuH0QAAABIAAAACwAAAJVcjoYvikcucG5n6wzwc+flkuJiYGDg9fRwCQLS"
    "bEDMwsEEJJXSbooAKX5PF8eQijnJD44w8DzhYmRIqGHqnHPuwX+gFIOnq5/LOqeEJgBQSwMEFAAACAgAAAAhXPYeVUlEAAAASAAA"
    "AA4AAADnlarlpJYv56m6LnBuZ+sM8HPn5ZLiYmBg4PX0cAkC0mxAzMLBBCSV0m6KACl+TxfHkIo5yQnHGXiecDEyeMsw/lRU1/gH"
    "lGLwdPVzWeeU0AQAUEsDBBQAAAgIAAAAIVyDFtyMAwAAAAEAAAANAAAA6Kqt44KT44GnLnR4dKsAAFBLAwQUAAAICAAAACFc1WvA"
    "ST8AAABFAAAACgAAAC4uL+Wkli5wbmfrDPBz5+WS4mJgYOD19HAJAtKMIMzBBCQnlAffA1I8ni6OIRVzkhNSUlgYGLgYWNLLO/WB"
    "4gyern4u65wSmgBQSwMEFAAAAAgAAAAhXIMW3IwDAAAAAQAAAA4AAABfX01BQ09TWC8xLnBuZ6sAAFBLAQIUAxQAAAAIAAAAIVxf"
    "jApuRQAAAEkAAAAGAAAAAAAAAAAAAACAAQAAAAAxMC5wbmdQSwECFAMUAAAAAAAAACFcpMAKV0gAAABIAAAABQAAAAAAAAAAAAAA"
    "gAFpAAAAMi5wbmdQSwECFAMUAAAACAAAACFc1Bp3EUUAAABJAAAABQAAAAAAAAAAAAAAgAHUAAAAMS5wbmdQSwECFAMUAAAICAAA"
    "ACFcMmhuH0QAAABIAAAACwAAAAAAAAAAAAAAgAE8AQAAlVyOhi+KRy5wbmdQSwECFAMUAAAICAAAACFc9h5VSUQAAABIAAAADgAA"
    "AAAAAAAAAAAAgAGpAQAA55Wq5aSWL+epui5wbmdQSwECFAMUAAAICAAAACFcgxbcjAMAAAABAAAADQAAAAAAAAAAAAAAgAEZAgAA"
    "6Kqt44KT44GnLnR4dFBLAQIUAxQAAAgIAAAAIVzVa8BJPwAAAEUAAAAKAAAAAAAAAAAAAACAAUcCAAAuLi/lpJYucG5nUEsBAhQD"
    "FAAAAAgAAAAhXIMW3IwDAAAAAQAAAA4AAAAAAAAAAAAAAIABrgIAAF9fTUFDT1NYLzEucG5nUEsFBgAAAAAIAAgAvgEAAN0CAAAA"
    "AA==";

} // namespace

class BookTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_book;

private slots:
    void initTestCase()
    {
        m_book = m_dir.filePath(QStringLiteral("巻 1.CBZ"));
        QFile file(m_book);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray::fromBase64(kBook));
    }

    void listsPictures()
    {
        QVERIFY(Book::isBook(m_book));
        QStringList names;
        for (const QString &path : Book::images(m_book))
            names << path.mid(m_book.size() + 1);
        QCOMPARE(names.first(3), (QStringList{QStringLiteral("1.png"), QStringLiteral("2.png"), QStringLiteral("10.png")}));
        QCOMPARE(names.size(), 5);
        QVERIFY(names.contains(QStringLiteral("番外/空.png")));
        QVERIFY(names.contains(QStringLiteral("表紙/絵.png")));
        QCOMPARE(FolderModel::files(m_book, MediaKind::Image), Book::images(m_book));
    }

    void readsPictures()
    {
        const QString first = m_book + QStringLiteral("/1.png");
        QCOMPARE(Book::of(first), m_book);
        QCOMPARE(Book::folderOf(m_book + QStringLiteral("/番外/空.png")), m_book);
        QCOMPARE(Book::folderOf(m_book), m_dir.path());
        QVERIFY(Book::exists(first) && Book::exists(m_book));
        QVERIFY(!Book::exists(m_book + QStringLiteral("/無い.png")));
        PictureCache cache;
        QCOMPARE(cache.get(first).pixelColor(1, 1), QColor(255, 0, 0));
        QCOMPARE(cache.get(m_book + QStringLiteral("/2.png")).pixelColor(1, 1), QColor(0, 255, 0));
        QCOMPARE(PictureCache::sizeOf(first), QSize(4, 6));
        QCOMPARE(PictureCache::sizeOf(m_book + QStringLiteral("/番外/空.png")), QSize(6, 4));
        QCOMPARE(Book::read(first, 8), QByteArray("\x89PNG\r\n\x1a\n", 8));
    }

    void refusesBrokenBooks()
    {
        QFile file(m_book);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray whole = file.readAll();
        for (const qsizetype size : {qsizetype(0), qsizetype(10), whole.size() / 2, whole.size() - 10}) {
            const QString path = m_dir.filePath(QStringLiteral("壊れた%1.zip").arg(size));
            QFile broken(path);
            QVERIFY(broken.open(QIODevice::WriteOnly));
            broken.write(whole.left(size));
            broken.close();
            QVERIFY(Book::images(path).isEmpty());
        }
        QVERIFY(QDir(m_dir.path()).mkdir(QStringLiteral("フォルダ.zip")));
        QVERIFY(!Book::isBook(m_dir.filePath(QStringLiteral("フォルダ.zip"))));
    }
};

QTEST_GUILESS_MAIN(BookTest)
#include "tst_Book.moc"
