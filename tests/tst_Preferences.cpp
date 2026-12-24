#include "Preferences.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class PreferencesTest : public QObject
{
    Q_OBJECT

    static QString theme() { return QStringLiteral("look.theme"); }
    static QString scale() { return QStringLiteral("look.scale"); }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { QSettings().clear(); }

    void everyFirstValueCanBeChosen()
    {
        Preferences p;
        const QVariantList items = p.items();
        QVERIFY(!items.isEmpty());
        for (const QVariant &row : items) {
            const QVariantMap item = row.toMap();
            const QString key = item.value(QStringLiteral("key")).toString();
            QVERIFY2(!item.value(QStringLiteral("label")).toString().isEmpty(), qPrintable(key));
            QVERIFY2(p.isDefault(key), qPrintable(key));
            QVERIFY2(p.set(key, p.value(key)), qPrintable(key));
        }
    }

    void remembersAndGoesBack()
    {
        {
            Preferences p;
            QSignalSpy changed(&p, &Preferences::changed);
            QVERIFY(p.set(theme(), QStringLiteral("light")));
            QVERIFY(p.set(scale(), 1.15));
            QCOMPARE(changed.count(), 2);
        }
        Preferences p;
        QCOMPARE(p.value(theme()).toString(), QStringLiteral("light"));
        QCOMPARE(p.value(scale()).toDouble(), 1.15);
        p.reset(theme());
        QVERIFY(p.isDefault(theme()));
        QVERIFY(!p.isDefault(scale()));
        p.resetAll();
        QVERIFY(p.isDefault(scale()));
    }

    void refusesNonsense()
    {
        Preferences p;
        QTest::ignoreMessage(QtWarningMsg, "受け付けない設定: look.theme");
        QVERIFY(!p.set(theme(), QStringLiteral("rainbow")));
        QTest::ignoreMessage(QtWarningMsg, "受け付けない設定: no.such");
        QVERIFY(!p.set(QStringLiteral("no.such"), 1));
        QVERIFY(p.isDefault(theme()));
    }

    void travelsToAnotherComputer()
    {
        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("設定.json")));
        const QVariantMap keys{{QStringLiteral("music.next"), QStringList{QStringLiteral("Ctrl+,"), QStringLiteral("N")}}};
        {
            Preferences p;
            p.set(theme(), QStringLiteral("light"));
            p.set(QStringLiteral("video.step"), 10);
            p.setBindings(keys);
            QCOMPARE(p.exportTo(file), QString());
        }
        QSettings().clear();
        Preferences p;
        QSignalSpy imported(&p, &Preferences::bindingsImported);
        QCOMPARE(p.importFrom(file), QString());
        QCOMPARE(p.value(theme()).toString(), QStringLiteral("light"));
        QCOMPARE(p.value(QStringLiteral("video.step")).toInt(), 10);
        QCOMPARE(imported.count(), 1);
        QCOMPARE(p.bindings().value(QStringLiteral("music.next")).toStringList(),
                 keys.value(QStringLiteral("music.next")).toStringList());

        QFile other(dir.filePath(QStringLiteral("x.json")));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("{\"a\":1}");
        other.close();
        QVERIFY(!p.importFrom(QUrl::fromLocalFile(other.fileName())).isEmpty());
        QCOMPARE(p.value(theme()).toString(), QStringLiteral("light"));
    }
};

QTEST_GUILESS_MAIN(PreferencesTest)
#include "tst_Preferences.moc"
