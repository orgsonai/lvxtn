#include "PictureCache.h"
#include "Spread.h"

#include <QImage>
#include <QTemporaryDir>
#include <QTest>

class SpreadTest : public QObject
{
    Q_OBJECT

    // 名前に w が付くものだけ横長
    static QSize size(const QString &name) { return name.contains(QLatin1Char('w')) ? QSize(6, 4) : QSize(4, 6); }

private slots:
    void turnsPages()
    {
        const QStringList files{QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3w"),
                                QStringLiteral("4"), QStringLiteral("5"), QStringLiteral("6")};
        Spread way;
        QCOMPARE(way.next(files, 0, size), 1);
        QCOMPARE(way.page(files, 0, size), QStringLiteral("0"));
        const auto walk = [&] {
            QStringList seen;
            for (qsizetype at = 0; at >= 0; at = way.next(files, at, size))
                seen << Spread::split(way.page(files, at, size)).join(QLatin1Char('+'));
            return seen.join(QLatin1Char(' '));
        };
        way.on = true;
        QCOMPARE(walk(), QStringLiteral("0+1 2 3w 4+5 6"));
        way.cover = true;
        QCOMPARE(walk(), QStringLiteral("0 1+2 3w 4+5 6"));
        way.leftward = true; // 先に読む方が右
        QCOMPARE(walk(), QStringLiteral("0 2+1 3w 5+4 6"));

        QCOMPARE(way.previous(files, 4, size), 3);
        QCOMPARE(way.previous(files, 3, size), 1);
        QCOMPARE(way.previous(files, 1, size), 0);
        QCOMPARE(way.previous(files, 2, size), 1); // 1 枚ずらして見ていた
        QCOMPARE(way.previous(files, 0, size), -1);
        QCOMPARE(way.next(files, 6, size), -1);
        QCOMPARE(way.next(files, -1, size), 0);
        QCOMPARE(way.next({}, -1, size), -1);
    }

    void drawsTwoAsOne()
    {
        QTemporaryDir dir;
        QImage left(4, 6, QImage::Format_RGB32);
        left.fill(Qt::red);
        QImage right(8, 12, QImage::Format_RGB32);
        right.fill(Qt::blue);
        const QString a = dir.filePath(QStringLiteral("a.png"));
        const QString b = dir.filePath(QStringLiteral("b.png"));
        QVERIFY(left.save(a) && right.save(b));
        const QString page = Spread::join(a, b);
        QCOMPARE(PictureCache::sizeOf(page), QSize(16, 12)); // 低い方を、高い方に揃える
        PictureCache cache;
        const QImage image = cache.get(page);
        QCOMPARE(image.size(), QSize(16, 12));
        QCOMPARE(image.pixelColor(2, 6), QColor(Qt::red));
        QCOMPARE(image.pixelColor(12, 6), QColor(Qt::blue));
        QCOMPARE(cache.get(Spread::join(a, dir.filePath(QStringLiteral("無い.png")))).size(), QSize(4, 6));
    }
};

QTEST_GUILESS_MAIN(SpreadTest)
#include "tst_Spread.moc"
