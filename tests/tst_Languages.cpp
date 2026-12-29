#include "Languages.h"

#include <QFile>
#include <QMultiHash>
#include <algorithm>
#include <QMap>
#include <QRegularExpression>
#include <QTest>
#include <QXmlStreamReader>

class LanguagesTest : public QObject
{
    Q_OBJECT

    // 文の中の、置き換わる所
    static QStringList slots_(const QString &text)
    {
        static const QRegularExpression mark(QStringLiteral(R"(%\d|%n|\*\.[A-Za-z0-9]+)"));
        QStringList all;
        for (auto it = mark.globalMatch(text); it.hasNext();)
            all << it.next().captured();
        all.removeDuplicates(); // 訳では、同じものを 1 度しか書かないことがある
        all.sort();
        return all;
    }

private slots:
    void picks()
    {
        const auto code = [](const char *chosen, const QStringList &system) { return Languages::pick(QString::fromLatin1(chosen), system).code; };
        const auto l = [](const char *name) { return QStringList{QString::fromLatin1(name)}; };
        QCOMPARE(code("system", l("ja-JP")), QStringLiteral("ja"));
        QCOMPARE(code("ko", l("ja-JP")), QStringLiteral("ko"));
        QCOMPARE(code("", l("de-AT")), QStringLiteral("de"));
        QCOMPARE(code("system", l("pt-PT")), QStringLiteral("pt_BR"));
        QCOMPARE(code("system", l("zh-CN")), QStringLiteral("zh_CN"));
        QCOMPARE(code("system", l("zh-HK")), QStringLiteral("zh_TW"));
        QCOMPARE(code("system", l("zh-Hant-TW")), QStringLiteral("zh_TW"));
        QCOMPARE(code("system", l("sw-KE")), QStringLiteral("en"));
        QCOMPARE(code("system", {QStringLiteral("sw-KE"), QStringLiteral("fr-FR")}), QStringLiteral("fr")); // 次の候補
        QCOMPARE(code("system", {}), QStringLiteral("en"));
    }

    // 元の文 → 訳（同じ元の文に訳が 2 つ以上あることもある）
    static QMultiHash<QString, QString> read(const QString &code)
    {
        QMultiHash<QString, QString> all;
        QFile file(QStringLiteral(I18N "/lvxtn_%1.ts").arg(code));
        if (!file.open(QIODevice::ReadOnly))
            return all;
        QXmlStreamReader xml(&file);
        QString source;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (xml.name() == QLatin1String("source"))
                source = xml.readElementText();
            else if (xml.name() == QLatin1String("translation"))
                all.insert(source, xml.readElementText(QXmlStreamReader::IncludeChildElements));
        }
        return all;
    }

    // 文の中で「設定の名前」を引いている時は、その名前の訳と同じ言葉で引く
    void quotedNames_data() { complete_data(); }
    void quotedNames()
    {
        QFETCH(QString, code);
        const QMultiHash<QString, QString> all = read(code);
        QVERIFY(!all.isEmpty());
        static const QRegularExpression quote(QStringLiteral("「([^」%]+)」"));
        for (auto it = all.cbegin(); it != all.cend(); ++it) {
            for (auto m = quote.globalMatch(it.key()); m.hasNext();) {
                const QString name = m.next().captured(1);
                if (name == QStringLiteral("…"))
                    continue;
                QVERIFY2(all.contains(name), qPrintable(QStringLiteral("画面に無い名前を引いている: ") + it.key()));
                const QStringList names = all.values(name);
                const bool found = std::any_of(names.cbegin(), names.cend(), [&](const QString &n) { return it.value().contains(n); });
                QVERIFY2(found, qPrintable(it.value() + QStringLiteral(" ← ") + names.join(QStringLiteral(" / "))));
            }
        }
    }

    // どの言語にも訳があり、%1 などが抜けていない
    void complete_data()
    {
        QTest::addColumn<QString>("code");
        for (const Languages::Language &language : Languages::all().mid(1))
            QTest::newRow(qPrintable(language.code)) << language.code;
    }
    void complete()
    {
        QFETCH(QString, code);
        QFile file(QStringLiteral(I18N "/lvxtn_%1.ts").arg(code));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        QXmlStreamReader xml(&file);
        QString source;
        int count = 0;
        while (!xml.atEnd()) {
            xml.readNext();
            if (!xml.isStartElement())
                continue;
            if (xml.name() == QLatin1String("source")) {
                source = xml.readElementText();
            } else if (xml.name() == QLatin1String("translation")) {
                QVERIFY2(!xml.attributes().hasAttribute(QLatin1String("type")), qPrintable(source));
                QStringList forms;
                QString text;
                while (!(xml.readNext() == QXmlStreamReader::EndElement && xml.name() == QLatin1String("translation"))) {
                    if (xml.isStartElement())
                        forms << xml.readElementText();
                    else
                        text += xml.text();
                }
                for (const QString &form : forms.isEmpty() ? QStringList{text} : forms) {
                    QVERIFY2(!form.trimmed().isEmpty() || source.trimmed().isEmpty(), qPrintable(source));
                    QVERIFY2(slots_(form) == slots_(source), qPrintable(source + QStringLiteral(" → ") + form));
                }
                ++count;
            }
        }
        QVERIFY(!xml.hasError());
        QVERIFY(count > 1000);
    }
};

QTEST_GUILESS_MAIN(LanguagesTest)
#include "tst_Languages.moc"
