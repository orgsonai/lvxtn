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
    void oldZoomKeysMoveOnce()
    {
        const QVariantMap old{{QStringLiteral("image.zoomIn"), QStringList{QStringLiteral("+"), QStringLiteral("Ctrl+WheelUp")}},
                              {QStringLiteral("image.zoomOut"), QStringList{QStringLiteral("-"), QStringLiteral("Ctrl+WheelDown")}},
                              {QStringLiteral("video.back"), QStringList{QStringLiteral("Shift+WheelDown")}},
                              {QStringLiteral("play.toggle"), QStringList{QStringLiteral("P")}}};
        QSettings().remove(QStringLiteral("bindingsVersion"));
        QSettings().setValue(QStringLiteral("bindings"), old);
        Preferences preferences;
        QCOMPARE(preferences.bindings().keys(), QStringList{QStringLiteral("play.toggle")});
        preferences.setBindings(old); // 新しい版で、自分で外した
        QCOMPARE(preferences.bindings(), old);
        QSettings().remove(QStringLiteral("bindings"));
    }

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

    void amounts_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("kept"); // 空なら、受け付けない
        const auto row = [](const char *typed, const char *kept) {
            QTest::newRow(typed) << QString::fromUtf8(typed) << QString::fromUtf8(kept);
        };
        row("7", "7s");
        row("0.25", "0.25s");
        row("2.5%", "2.5%");
        row("１２．５％", "12.5%");
        row("90秒", "90s");
        row("1:30", "90s");
        row("1:00:05", "3605s");
        row("1分30秒", "90s");
        row("2 分", "120s");
        row("0", "");
        row("-5", "");
        row("101%", "");
        row("abc", "");
        row("", "");
    }
    void amounts()
    {
        QFETCH(QString, typed);
        QFETCH(QString, kept);
        Preferences p;
        const QString step = QStringLiteral("video.step");
        QCOMPARE(p.set(step, typed), !kept.isEmpty());
        QCOMPARE(p.value(step).toString(), kept.isEmpty() ? QStringLiteral("5s") : kept);
    }

    void speedAmounts()
    {
        Preferences p;
        const QString step = QStringLiteral("video.speedStep");
        for (const char *typed : {"0.05", "0.05x", "０．０５倍", "0.05×"}) {
            QVERIFY(p.set(step, QStringLiteral("0.5")));
            QVERIFY(p.set(step, QString::fromUtf8(typed)));
            QCOMPARE(p.value(step).toString(), QStringLiteral("0.05x"));
        }
        for (const char *typed : {"0", "1.5", "5s", "5%"})
            QVERIFY(!p.set(step, QString::fromUtf8(typed)));
        QVERIFY(!p.set(QStringLiteral("video.step"), QStringLiteral("2x")));
    }

    // 前の版は、選んだ数だけを覚えていた
    void oldAmountsKeepTheirUnit()
    {
        QSettings().setValue(QStringLiteral("video.step"), 30);
        QSettings().setValue(QStringLiteral("video.jump"), 2);
        QSettings().setValue(QStringLiteral("volume.step"), 10);
        Preferences p;
        QCOMPARE(p.value(QStringLiteral("video.step")).toString(), QStringLiteral("30s"));
        QCOMPARE(p.value(QStringLiteral("video.jump")).toString(), QStringLiteral("2%"));
        QCOMPARE(p.value(QStringLiteral("volume.step")).toString(), QStringLiteral("10%"));
        QVERIFY(!p.set(QStringLiteral("volume.step"), QStringLiteral("5s")));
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
        QCOMPARE(p.value(QStringLiteral("video.step")).toString(), QStringLiteral("10s"));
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
