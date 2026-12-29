#include "SongJoin.h"

#include <QTest>

using namespace SongJoin;

class SongJoinTest : public QObject
{
    Q_OBJECT

    static Clip clip(int id, double length, double gap = 0, int lane = 0)
    {
        Clip c;
        c.id = id;
        c.lane = lane;
        c.gap = gap;
        c.to = length;
        return c;
    }
    static QList<int> ids(const QList<Clip> &clips)
    {
        QList<int> all;
        for (const Clip &c : clips)
            all << c.id;
        return all;
    }

private slots:
    // 間は、空白にも重なりにもなる
    void placesInOrder()
    {
        const QList<Clip> clips{clip(1, 60), clip(2, 40, 3), clip(3, 50, -5), clip(4, 10, 20, 1)};
        const QList<Place> all = places(clips);
        QCOMPARE(all[1].at, 63.0);
        QCOMPARE(all[2].at, 98.0);
        QCOMPARE(all[1].out, 5.0);
        QCOMPARE(all[2].in, 5.0);
        QCOMPARE(all[3].at, 20.0); // 別の段は、頭から数える
        QCOMPARE(lengthOf(clips), 148.0);
        QVERIFY(overlaps(clips));
        QVERIFY(!overlaps({clip(1, 60), clip(2, 40, 3)}));
    }

    void keepsGapsPossible()
    {
        const QList<Clip> clips = settled({clip(1, 60, -4), clip(2, 8, -20), clip(3, 200, -90), clip(4, 200, -90), clip(5, 5, 99999)});
        QCOMPARE(clips[0].gap, 0.0);   // 頭より前には置けない
        QCOMPARE(clips[1].gap, -4.0);  // 短い方の半分まで
        QCOMPARE(clips[2].gap, -4.0);
        QCOMPARE(clips[3].gap, -30.0); // 30 秒まで
        QCOMPARE(clips[4].gap, 3600.0);
    }

    void dragsAlongTheLane()
    {
        const QList<Clip> clips{clip(1, 60), clip(2, 40), clip(3, 50)};
        Moved m = moved(clips, 2, 0, 63); // 3 秒空ける。後ろも一緒に動く
        QCOMPARE(m.what, QStringLiteral("gap"));
        QCOMPARE(m.gap, 3.0);
        QCOMPARE(places(m.clips)[2].at, 103.0);
        QCOMPARE(moved(clips, 2, 0, 60.2, 0.5).what, QString()); // ほとんど動いていない
        m = moved(clips, 3, 0, 10); // 1 の真ん中より後ろ、2 の真ん中より前
        QCOMPARE(m.what, QStringLiteral("order"));
        QCOMPARE(ids(m.clips), (QList<int>{1, 3, 2}));
        QCOMPARE(ids(moved(clips, 3, 0, 0).clips), (QList<int>{3, 1, 2}));
        QCOMPARE(ids(moved(clips, 1, 0, 200).clips), (QList<int>{2, 3, 1}));
        // 間は曲でなく、場所に付いている
        const QList<Clip> spaced{clip(1, 60), clip(2, 40, 3), clip(3, 50, 7)};
        const QList<Clip> turned = swapped(spaced, 3, -1);
        QCOMPARE(ids(turned), (QList<int>{1, 3, 2}));
        QCOMPARE(turned[1].gap, 3.0);
        QCOMPARE(turned[2].gap, 7.0);
        QCOMPARE(swapped(spaced, 1, -1), spaced);
    }

    void dragsToAnotherLane()
    {
        const QList<Clip> clips{clip(1, 60), clip(2, 40), clip(3, 50)};
        Moved m = moved(clips, 2, 1, 10);
        QCOMPARE(m.what, QStringLiteral("lane"));
        QList<Place> all = places(m.clips);
        QCOMPARE(ids(m.clips), (QList<int>{1, 3, 2}));
        QCOMPARE(all[1].at, 60.0); // 抜けた所は詰まる
        QCOMPARE(all[2].at, 10.0);
        // 入った段の、後ろの曲は動かない
        const QList<Clip> two{clip(1, 60), clip(2, 10, 5, 1), clip(3, 10, 30, 1), clip(4, 10)};
        m = moved(two, 4, 1, 20);
        all = places(m.clips);
        QCOMPARE(ids(m.clips), (QList<int>{1, 2, 4, 3}));
        QCOMPARE(all[2].at, 20.0);
        QCOMPARE(all[3].at, 45.0);
        // 入りきらなければ、後ろへずらす
        all = places(moved(two, 1, 1, 0).clips);
        QVERIFY(all.size() == 4);
        for (const Place &p : all)
            QVERIFY(p.in == 0);
    }

    // 重ならない曲は、いくつあっても 1 列。窓の外の曲は読まない
    void asksOnlyForWhatIsNeeded()
    {
        QList<Clip> clips;
        QList<Song> songs;
        for (int i = 0; i < 50; ++i) {
            clips << clip(i + 1, 100, i ? 1 : 0);
            clips.last().song = i;
            songs << Song{QStringLiteral("/曲/%1.flac").arg(i), 0, 100};
        }
        const Render all = render(clips, songs, 44100, false, false);
        QCOMPARE(all.inputs.count(QStringLiteral("-i")), 50);
        QVERIFY(!all.graph.contains(QStringLiteral("amix")));
        const Render part = render(clips, songs, 44100, false, false, 150, 250);
        QCOMPARE(part.inputs.count(QStringLiteral("-i")), 2);
        const Render blank = render(clips, songs, 44100, false, false, 100.2, 100.8);
        QVERIFY(blank.inputs.isEmpty());
        QVERIFY(blank.graph.startsWith(QStringLiteral("anullsrc")));
    }
};

QTEST_GUILESS_MAIN(SongJoinTest)
#include "tst_SongJoin.moc"
