#include "ColorBook.h"
#include "ColorState.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class ColorBookTest : public QObject
{
    Q_OBJECT

private slots:
    void twoAppsKeepBoth()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("c.json"));
        const QVariantMap dark{{QStringLiteral("brightness"), -10.0}};
        {
            ColorBook one(file), two(file);
            one.save(QStringLiteral("暗い"), dark);
            two.save(QStringLiteral("別の"), dark);
            one.keep(QStringLiteral("/a.png"), dark);
            two.remove(QStringLiteral("別の"));
        }
        const ColorBook now(file);
        QCOMPARE(now.names(), QStringList{QStringLiteral("暗い")});
        QCOMPARE(now.of(QStringLiteral("/a.png")), dark);
    }

    void remembers()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("深い/colors.json"));
        const QString path = QStringLiteral("/絵.jpg");
        ColorState state;
        QVERIFY(state.values().isEmpty()); // 何も変えていなければ空
        state.setProperty("brightness", 12);
        state.setProperty("hue", -30);
        const QVariantMap values = state.values();
        QCOMPARE(values.size(), 2);
        {
            ColorBook book(file);
            book.save(QStringLiteral("  夜  "), values);
            book.save(QStringLiteral(" "), values);
            book.keep(path, values);
        } // 書く前に終わっても残る
        ColorBook book(file);
        QCOMPARE(book.names(), QStringList{QStringLiteral("夜")});
        QCOMPARE(book.nameOf(values), QStringLiteral("夜"));
        state.reset();
        state.setProperty("gamma", 5);
        QCOMPARE(book.nameOf(state.values()), QString());
        state.setValues(book.of(path)); // 前の値は残らない
        QCOMPARE(state.values(), values);
        state.setValues({});
        QVERIFY(state.plain());
        book.keep(path, {});
        QVERIFY(book.of(path).isEmpty());
        book.remove(QStringLiteral("夜"));
        QVERIFY(book.names().isEmpty());
    }

    void lut()
    {
        QTemporaryDir dir;
        const auto put = [&](const char *name, const QByteArray &text) {
            QFile out(dir.filePath(QString::fromUtf8(name)));
            [[maybe_unused]] const bool ok = out.open(QIODevice::WriteOnly) && out.write(text) >= 0;
            return QUrl::fromLocalFile(out.fileName());
        };
        ColorState state;
        QCOMPARE(state.useLut(put("映画 1.cube", "LUT_1D_SIZE 2\n1 1 1\n0 0 0\n")), QString());
        QVERIFY(!state.plain());
        QCOMPARE(state.property("lutSize").toInt(), 64);
        const QVariantMap values = state.values();
        QVERIFY(!state.useLut(put("壊れ.cube", "x")).isEmpty()); // 開けない時は、前のまま
        QCOMPARE(state.values(), values);
        state.reset();
        QVERIFY(state.plain());
        state.setValues(values);
        QCOMPARE(state.values(), values);
        // 残した後でファイルが消えたら、LUT だけ外れる
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("映画 1.cube"))));
        state.setValues(values);
        QVERIFY(state.plain());
    }
};

QTEST_GUILESS_MAIN(ColorBookTest)
#include "tst_ColorBook.moc"
