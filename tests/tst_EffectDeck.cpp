#include "EffectDeck.h"
#include "Preferences.h"

#include <QDir>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

class EffectDeckTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { QSettings().clear(); }

    void everyEffectHasAShader()
    {
        QStringList files;
        for (const QString &name : QDir(QStringLiteral(EFFECTS)).entryList({QStringLiteral("*.frag")}))
            files << name.chopped(5);
        QStringList ids = EffectDeck::ids();
        ids.sort();
        QCOMPARE(files, ids);
    }

    void randomShowsEachOnce()
    {
        Preferences preferences;
        EffectDeck deck(&preferences);
        const qsizetype all = deck.used().size();
        QSet<QString> seen{deck.now()};
        for (qsizetype i = 1; i < all; ++i) {
            deck.turn();
            seen << deck.now();
        }
        QCOMPARE(seen.size(), all);
        for (int i = 0; i < 100; ++i) { // 混ぜ直す時も、同じものが続かない
            const QString before = deck.now();
            deck.turn();
            QVERIFY(deck.now() != before);
        }
    }

    void onlyChosenOnes()
    {
        Preferences preferences;
        EffectDeck deck(&preferences);
        for (const QString &id : EffectDeck::ids().mid(2))
            deck.use(id, false);
        const QStringList two = EffectDeck::ids().mid(0, 2);
        QCOMPARE(deck.used(), two);
        deck.show(two[0]);
        deck.step(-1);
        QCOMPARE(deck.now(), two[1]);
        deck.use(two[1], false); // 出ているものを外す
        QCOMPARE(deck.now(), two[0]);
        deck.turn(); // 1 つだけなら替わらない
        QCOMPARE(deck.now(), two[0]);
        deck.use(two[0], false);
        QCOMPARE(deck.now(), QString());
        deck.setOn(false);
        deck.setOn(true); // 全部外したまま入れたら、全部に戻す
        QCOMPARE(deck.used(), EffectDeck::ids());

        deck.use(QStringLiteral("nebula"), false);
        deck.setOn(false);
        QCOMPARE(deck.now(), QString());
        deck.show(QStringLiteral("nebula")); // 選んだら、出る
        QCOMPARE(deck.now(), QStringLiteral("nebula"));
        QVERIFY(deck.used().contains(QStringLiteral("nebula")));
        Preferences again;
        QCOMPARE(EffectDeck(&again).now(), QStringLiteral("nebula")); // 起動し直しても残る
    }
};

QTEST_GUILESS_MAIN(EffectDeckTest)
#include "tst_EffectDeck.moc"
