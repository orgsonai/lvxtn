#include "Relocate.h"

#include <QTest>

class RelocateTest : public QObject
{
    Q_OBJECT

    static QString s(const char *text) { return QString::fromUtf8(text); }

private slots:
    void usesTheFolderToDecide()
    {
        const auto result = Relocate::match({s("/old/A/01.flac"), s("/old/B/01.flac")},
                                            {s("/new/x/B/01.flac"), s("/new/x/A/01.FLAC")});
        QCOMPARE(result.found.value(s("/old/A/01.flac")), s("/new/x/A/01.FLAC"));
        QCOMPARE(result.found.value(s("/old/B/01.flac")), s("/new/x/B/01.flac"));
        QCOMPARE(result.unsure, 0);
    }

    void doesNotGuess()
    {
        // 候補が 2 つ
        auto result = Relocate::match({s("/old/A/01.flac")}, {s("/new/B/01.flac"), s("/new/C/01.flac")});
        QVERIFY(result.found.isEmpty());
        QCOMPARE(result.unsure, 1);
        // 2 曲が 1 つのファイルを取り合う
        result = Relocate::match({s("/old/A/01.flac"), s("/old/B/01.flac")}, {s("/new/C/01.flac")});
        QVERIFY(result.found.isEmpty());
        QCOMPARE(result.unsure, 2);
        // よく合う方がある
        result = Relocate::match({s("/old/A/01.flac"), s("/old/B/01.flac")}, {s("/new/B/01.flac")});
        QCOMPARE(result.found.size(), 1);
        QCOMPARE(result.found.value(s("/old/B/01.flac")), s("/new/B/01.flac"));
        QCOMPARE(result.unsure, 1);
        // 同じ名前が無い
        QCOMPARE(Relocate::match({s("/old/x.mp3")}, {}).unsure, 0);
    }

    void macNames()
    {
        const QString split = s("ガ.mp3").normalized(QString::NormalizationForm_D);
        const auto result = Relocate::match({s("/old/ガ.mp3")}, {s("/new/") + split});
        QCOMPARE(result.found.size(), 1);
    }
};

QTEST_APPLESS_MAIN(RelocateTest)
#include "tst_Relocate.moc"
