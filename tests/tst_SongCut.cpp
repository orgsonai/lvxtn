#include "SongCut.h"

#include <QTest>

#include <cmath>

using namespace SongCut;

class SongCutTest : public QObject
{
    Q_OBJECT

private slots:
    void mergesCuts()
    {
        QList<Range> cuts = add({}, {60, 90}, 250);
        cuts = add(cuts, {10, 5}, 250); // 逆に引いても同じ
        QCOMPARE(cuts, (QList<Range>{{5, 10}, {60, 90}}));
        cuts = add(cuts, {80, 100}, 250);
        QCOMPARE(cuts, (QList<Range>{{5, 10}, {60, 100}}));
        QCOMPARE(add(cuts, {10.02, 20}, 250).first(), (Range{5, 20})); // すき間が短すぎる
        QCOMPARE(add(cuts, {0.01, 1}, 250).first(), (Range{0, 1}));
        QCOMPARE(add(cuts, {240, 999}, 250).last(), (Range{240, 250}));
        QCOMPARE(add(cuts, {30, 30}, 250), cuts);
    }

    void givesBack()
    {
        QCOMPARE(giveBack({{60, 90}}, {70, 80}, 250), (QList<Range>{{60, 70}, {80, 90}}));
        QCOMPARE(giveBack({{60, 90}}, {50, 70}, 250), (QList<Range>{{70, 90}}));
        QCOMPARE(giveBack({{60, 90}}, {60, 90}, 250), QList<Range>());
        QCOMPARE(giveBack({{60, 90}}, {10, 20}, 250), (QList<Range>{{60, 90}}));
    }

    // 200 Hz（1 周 5 ミリ秒）を、半周ずれた所で切る。半周ずらした所へつなぐ
    void findsTheMatchingWave()
    {
        const int rate = 8000;
        QList<qint16> wave(10 * rate);
        for (qsizetype i = 0; i < wave.size(); ++i)
            wave[i] = qint16(10000 * std::sin(2 * M_PI * 200 * double(i) / rate));
        const Sound sound{wave.constData(), wave.size(), rate};
        const Seam seam = join(sound, {2, 4.0025}, 10, true);
        QVERIFY2(seam.match > 0.99, qPrintable(QString::number(seam.match)));
        QVERIFY(std::abs(std::abs(seam.shift) - 0.0025) < 0.0002);
        QCOMPARE(seam.left, 2.0);

        const Seam plain = join(sound, {2, 4.0025}, 10, false);
        QCOMPARE(plain.right, 4.0025);
        QVERIFY(plain.match < -0.9);
        // 次に消す所を越えない
        QVERIFY(join(sound, {2, 4.0025}, 4.0030, true).right <= 4.0031);
    }

    // 似た所が 1 か所だけ（0.12 秒後ろ）にある
    void findsTheMatchingPlace()
    {
        const int rate = 8000;
        QList<qint16> noise(10 * rate);
        quint32 seed = 1;
        for (qint16 &sample : noise) {
            seed = seed * 1664525 + 1013904223;
            sample = qint16(int(seed >> 18) - 8192);
        }
        const qsizetype by = qsizetype((6.12 - 3.0) * rate);
        for (qsizetype i = 2 * rate; i < 4 * rate; ++i)
            noise[i + by] = noise[i];
        const Seam seam = join({noise.constData(), noise.size(), rate}, {3, 6}, 10, true);
        QVERIFY2(std::abs(seam.shift - 0.12) < 0.0002, qPrintable(QString::number(seam.shift)));
        QVERIFY(seam.match > 0.99);
    }

    void mapsTimes()
    {
        // 4:10 の曲から 1:00〜1:30.12 を消す → 3:39.88
        const QList<Piece> parts = pieces({{60, 90}}, {{60, 90.12, 0.12, 0.8, 0.04}}, 250);
        QCOMPARE(parts.size(), 2);
        QVERIFY(std::abs(lengthOf(parts) - 219.88) < 1e-9);
        QCOMPARE(toResult(parts, 30), 30.0);
        QCOMPARE(toResult(parts, 75), 60.0); // 消した所は、つなぎ目
        QVERIFY(std::abs(toResult(parts, 100) - 69.88) < 1e-9);
        QVERIFY(std::abs(toOriginal(parts, 69.88) - 100) < 1e-9);
        QCOMPARE(toOriginal(parts, 999), 250.0);
        // 頭と終わりだけを消すと、1 つの部分が残る
        const QList<Piece> middle = pieces({{0, 10}, {200, 250}}, {{0, 10}, {200, 250}}, 250);
        QCOMPARE(middle.size(), 1);
        QCOMPARE(lengthOf(middle), 190.0);
    }

    void writesGraph()
    {
        const QString whole = graph(pieces({}, {}, 250), 250, 0, 0);
        QCOMPARE(whole, QStringLiteral("[0:a:0]asetpts=N/SR/TB,atrim=0.000000:250.000000,asetpts=PTS-STARTPTS[out]"));
        const QString two = graph(pieces({{60, 90}}, {{60, 90, 0, 0.8, 0.04}}, 250), 250, 0, 3, QStringLiteral("volume=1dB"));
        QVERIFY2(two.contains(QStringLiteral("atrim=0.000000:60.020000")) && two.contains(QStringLiteral("atrim=89.980000:250.000000"))
                     && two.contains(QStringLiteral("acrossfade=d=0.040000:c1=tri"))
                     && two.endsWith(QStringLiteral(",afade=t=out:st=217.000000:d=3.000000,volume=1dB[out]")),
                 qPrintable(two));
    }
};

QTEST_GUILESS_MAIN(SongCutTest)
#include "tst_SongCut.moc"
