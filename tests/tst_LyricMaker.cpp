#include "LyricMaker.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

class LyricMakerTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString at(const char *name) const { return m_dir->filePath(QString::fromUtf8(name)); }
    static QString read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

private slots:
    void init() { m_dir = std::make_unique<QTemporaryDir>(); }

    void splits_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("wanted");
        QTest::addRow("かな") << "きょうは晴れ、だ" << "きょ|う|は|晴|れ、|だ";
        QTest::addRow("英語") << "I don't know, baby" << "I |don't |know, |baby";
        QTest::addRow("混ざり") << "夜のSky は「青い」" << "夜|の|Sky |は|「青|い」";
        QTest::addRow("絵文字") << "𠮷野👨‍👩‍👧" << "𠮷|野|👨‍👩‍👧";
        QTest::addRow("記号だけ") << "……" << "……";
        QTest::addRow("空") << "" << "";
    }
    void splits()
    {
        QFETCH(QString, text);
        QFETCH(QString, wanted);
        const QStringList units = LyricMaker::split(text);
        QCOMPARE(units.join(QLatin1Char('|')), wanted);
        QCOMPARE(units.join(QString()), text);
    }

    void linesThenLetters()
    {
        LyricMaker maker(at("lyrics.json"));
        maker.open(at("朝.flac"), {});
        QCOMPARE(maker.stage(), 0);
        maker.setText(QStringLiteral("夜明け\n\n  歩く  \n\n"));
        QCOMPARE(maker.count(), 3);
        QVERIFY(!maker.save(true).isEmpty()); // 時刻がまだ無い
        maker.setStage(1);
        maker.mark(1.0);
        QCOMPARE(maker.row(), 2); // 空の行は飛ばす
        maker.mark(4.004);
        QCOMPARE(maker.left(), 0);
        maker.mark(9); // 最後まで行ったら何もしない
        maker.nudge(0.01); // 直前に付けた行
        QCOMPARE(maker.timeOf(2), QStringLiteral("0:04.01"));
        QCOMPARE(maker.lyrics().toLrc(), QStringLiteral("[00:01.00]夜明け\n\n[00:04.01]歩く\n"));

        maker.setStage(2);
        QCOMPARE(maker.row(), 0);
        maker.mark(1.1);
        maker.mark(1.5);
        maker.mark(2.0);
        QCOMPARE(maker.row(), 2);
        maker.finish(3.0); // 夜明け、の歌い終わり
        maker.mark(4.0);
        QCOMPARE(maker.unit(), 1);
        maker.nudge(-0.1); // 「歩」
        maker.finish(5.0); // 「く」を付けずに終わる
        QCOMPARE(maker.lyrics().toLrc(),
                 QStringLiteral("[00:01.10]<00:01.10>夜<00:01.50>明<00:02.00>け<00:03.00>\n\n[00:03.90]<00:03.90>歩く<00:05.00>\n"));
        for (int i = 0; i < 3; ++i)
            maker.undo();
        QCOMPARE(maker.unit(), 0);
        QCOMPARE(maker.timeOf(2), QStringLiteral("0:04.01"));
        QCOMPARE(maker.resumeAt(), 4.014 - 1.5);
    }

    // 行の時刻を付け直すと、文字の時刻も同じだけ動く
    void movesTogether()
    {
        LyricMaker maker(at("lyrics.json"));
        maker.open(at("朝.flac"), Lyrics::parse(QStringLiteral("[00:01.00]<00:01.00>夜<00:01.50>明け<00:02.00>\n[00:05.00]歩く")));
        QCOMPARE(maker.stage(), 2);
        maker.setStage(1);
        maker.go(0);
        maker.mark(2.0);
        QVERIFY(maker.lyrics().toLrc().startsWith(QStringLiteral("[00:02.00]<00:02.00>夜<00:02.50>明け<00:03.00>\n")));
        // 歌詞を直しても、変えていない行の時刻は残る
        maker.setText(QStringLiteral("前の行\n夜明け\n走る"));
        QCOMPARE(maker.timeOf(0), QString());
        QCOMPARE(maker.timeOf(1), QStringLiteral("0:02.00"));
        QCOMPARE(maker.timeOf(2), QString());
        maker.setStage(2);
        maker.go(1);
        maker.mark(7); // 頭から付け直す
        QCOMPARE(maker.lyrics().lines[1].parts.size(), 1);
    }

    void keepsDraftAndOriginal()
    {
        QFile old(at("朝.lrc"));
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("[ti:朝の歌]\n[offset:500]\n[00:10.00]夜明け\n[00:20.00]歩く\n");
        old.close();
        const QString original = read(at("朝.lrc"));
        const Lyrics lyrics = Lyrics::parse(original);
        {
            LyricMaker maker(at("lyrics.json"));
            maker.open(at("朝.flac"), lyrics);
            maker.setText(QStringLiteral("夜明け\n歩く\n走る"));
        } // 途中で閉じた
        LyricMaker maker(at("lyrics.json"));
        maker.open(at("朝.flac"), lyrics);
        QCOMPARE(maker.count(), 3);
        QCOMPARE(maker.left(), 1);
        QCOMPARE(maker.save(true), QString());
        QCOMPARE(read(at("朝 (元の歌詞).lrc")), original);
        QCOMPARE(read(at("朝.lrc")), QStringLiteral("[ti:朝の歌]\n[00:09.50]夜明け\n[00:19.50]歩く\n走る\n"));
        maker.setStage(1);
        maker.mark(30);
        QCOMPARE(maker.save(false), QString());
        QCOMPARE(read(at("朝 (元の歌詞).lrc")), original); // 控えは最初のもの
        QCOMPARE(maker.save(true), QString());
        QCOMPARE(Lyrics::parse(read(at("朝.lrc"))).lines.size(), 3);
        maker.close();
        QCOMPARE(maker.path(), QString());
        maker.mark(1); // 閉じた後に押しても何も起きない
    }
};

QTEST_GUILESS_MAIN(LyricMakerTest)
#include "tst_LyricMaker.moc"
