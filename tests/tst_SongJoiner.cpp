#include "EncodePlan.h"
#include "SongJoiner.h"

#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

class SongJoinerTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString at(const char *name) const { return m_dir.filePath(QString::fromUtf8(name)); }
    static QByteArray run(const QString &program, const QStringList &arguments, bool log = false)
    {
        QProcess process;
        process.start(program, arguments);
        process.waitForFinished(30000);
        return log ? process.readAllStandardError() : process.readAllStandardOutput();
    }
    void make(const char *name, const char *source, const QStringList &how = {})
    {
        run(QStringLiteral("ffmpeg"), QStringList{QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                                                  QStringLiteral("-i"), QString::fromLatin1(source)} + how + QStringList{at(name)});
        QVERIFY2(QFile::exists(at(name)), name);
    }
    static QList<qint16> samples(const QString &path, int rate = 44100)
    {
        const QByteArray raw = run(QStringLiteral("ffmpeg"), {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-i"), path, QStringLiteral("-f"),
                                   QStringLiteral("s16le"), QStringLiteral("-ac"), QStringLiteral("1"), QStringLiteral("-ar"), QString::number(rate), QStringLiteral("-")});
        const auto *data = reinterpret_cast<const qint16 *>(raw.constData());
        return QList<qint16>(data, data + raw.size() / 2);
    }
    // from 秒から size 秒の大きさ（実効値、0〜1）
    static double loud(const QList<qint16> &s, double from, double size = 0.1)
    {
        double sum = 0;
        const int a = int(from * 44100);
        const int n = int(size * 44100);
        for (int i = a; i < a + n; ++i)
            sum += std::pow(s.value(i) / 32768.0, 2);
        return std::sqrt(sum / n);
    }
    static QString saveAndWait(SongJoiner &joiner, const QVariantMap &options, const QString &to)
    {
        QSignalSpy saved(&joiner, &SongJoiner::saved);
        QSignalSpy failed(&joiner, &SongJoiner::failed);
        joiner.save(options, QUrl::fromLocalFile(to));
        for (int i = 0; i < 400 && saved.isEmpty() && failed.isEmpty(); ++i)
            QTest::qWait(50);
        if (!failed.isEmpty())
            return failed.first().first().toString();
        return saved.isEmpty() ? QStringLiteral("時間切れ") : QString();
    }
    SongJoiner::Source source(const char *name) const { return {at(name), {}, {}, {}, 0, 0, {}}; }
    static int id(const SongJoiner &joiner, int row) { return joiner.clips().at(row).toMap().value(QStringLiteral("id")).toInt(); }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        const QStringList s16{QStringLiteral("-sample_fmt"), QStringLiteral("s16")};
        make("甲.flac", "aevalsrc='0.4*sin(2*PI*440*t)|0.4*sin(2*PI*440*t)':s=44100:d=4", s16);
        make("乙.flac", "aevalsrc='0.1*sin(2*PI*660*t)':s=44100:d=6", s16);
        make("丙.mp3", "aevalsrc='0.2*sin(2*PI*550*t)':s=48000:d=5", {QStringLiteral("-b:a"), QStringLiteral("64k")});
        make("丁.mp3", "aevalsrc='0.2*sin(2*PI*330*t)':s=44100:d=5", {QStringLiteral("-b:a"), QStringLiteral("128k")});
    }

    // 空白は本当の無音で、長さも狂わない。切っていない曲は 1 つの違いも無い
    void leavesBlanks()
    {
        SongJoiner joiner(at("a.json"));
        joiner.open(QStringLiteral("x"), QStringLiteral("並び"), {source("甲.flac"), source("乙.flac")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        QCOMPARE(joiner.length(), 10.0);
        joiner.setGaps(2.5);
        QCOMPARE(joiner.length(), 12.5);
        QCOMPARE(joiner.formatFor({}), QStringLiteral("flac"));
        QCOMPARE(saveAndWait(joiner, {}, at("空白.flac")), QString());
        const QList<qint16> out = samples(at("空白.flac"));
        QCOMPARE(out.size(), 551250);
        for (int i = 4 * 44100; i < int(6.5 * 44100); ++i)
            QCOMPARE(out[i], qint16(0));
        const QList<qint16> a = samples(at("甲.flac"));
        QCOMPARE(out.mid(0, a.size()), a);
        const QList<qint16> b = samples(at("乙.flac"));
        QCOMPARE(out.mid(int(6.5 * 44100)), b);
        const QByteArray tags = run(QStringLiteral("ffprobe"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
                                    QStringLiteral("format_tags=title:stream=sample_fmt"), at("空白.flac")});
        QVERIFY2(tags.contains("空白") && tags.contains("sample_fmt=s16"), tags.constData());
    }

    void crossfadesAndLayers()
    {
        SongJoiner joiner(at("b.json"));
        joiner.open(QStringLiteral("x"), {}, {source("甲.flac"), source("乙.flac")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        joiner.setGaps(-1);
        QCOMPARE(joiner.length(), 9.0);
        QCOMPARE(saveAndWait(joiner, {}, at("重.flac")), QString());
        QList<qint16> out = samples(at("重.flac"));
        QCOMPARE(out.size(), 9 * 44100);
        QVERIFY(std::abs(loud(out, 2.5) - 0.283) < 0.005);
        const double middle = loud(out, 3.45); // どちらも 0.707 倍: √(0.2² + 0.05²)
        QVERIFY2(std::abs(middle - 0.206) < 0.02, qPrintable(QString::number(middle)));
        QVERIFY(std::abs(loud(out, 5) - 0.0707) < 0.005);
        // 段を分けると、そのままの大きさで同時に鳴る
        joiner.setGaps(0);
        joiner.move(id(joiner, 1), 1, 1);
        QCOMPARE(joiner.lanes(), 2);
        QCOMPARE(joiner.length(), 7.0);
        QCOMPARE(saveAndWait(joiner, {}, at("段.flac")), QString());
        out = samples(at("段.flac"));
        QVERIFY(std::abs(loud(out, 0.5) - 0.283) < 0.005);
        QVERIFY2(std::abs(loud(out, 2, 1) - std::sqrt(0.08 + 0.005)) < 0.01, qPrintable(QString::number(loud(out, 2, 1))));
        QVERIFY(std::abs(loud(out, 5) - 0.0707) < 0.005);
    }

    // 途中から作った試し聴きは、書き出したものと同じ所の同じ音。続きとの境目も合う
    void previewsTheSameSound()
    {
        SongJoiner joiner(at("c.json"));
        joiner.open(QStringLiteral("x"), {}, {source("甲.flac"), source("丁.mp3"), source("乙.flac")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        joiner.setGaps(-1.5);
        joiner.set(id(joiner, 1), QStringLiteral("fadeIn"), 2);
        joiner.set(id(joiner, 2), QStringLiteral("fadeOut"), 3);
        joiner.set(id(joiner, 2), QStringLiteral("from"), 0.7);
        QCOMPARE(saveAndWait(joiner, {}, at("全部.flac")), QString());
        const QList<qint16> whole = samples(at("全部.flac"));
        for (const double from : {1.234567, 3.1, 5.9, 8.8}) {
            QSignalSpy prepared(&joiner, &SongJoiner::prepared);
            joiner.prepare(from);
            QTRY_COMPARE_WITH_TIMEOUT(prepared.size(), 1, 20000);
            const QList<qint16> part = samples(prepared[0][0].toString());
            const qsizetype shift = std::llround(from * 44100);
            QCOMPARE(part.size(), whole.size() - shift);
            int worst = 0;
            for (qsizetype i = 0; i < part.size(); ++i)
                worst = std::max(worst, std::abs(part[i] - whole[shift + i]));
            QVERIFY2(worst <= 40, qPrintable(QStringLiteral("%1 秒から: %2").arg(from).arg(worst)));
        }
    }

    void evensTheSongs()
    {
        SongJoiner joiner(at("d.json"));
        joiner.open(QStringLiteral("x"), {}, {source("甲.flac"), source("乙.flac")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        joiner.setEven(true, -20);
        QCOMPARE(saveAndWait(joiner, {}, at("揃.flac")), QString());
        const QList<qint16> out = samples(at("揃.flac"));
        const double difference = 20 * std::log10(loud(out, 2) / loud(out, 7));
        QVERIFY2(std::abs(difference) < 1, qPrintable(QString::number(difference))); // 1 本の音も、2 本の音と同じ大きさに
        QVERIFY2(std::abs(loud(out, 7) - 0.077) < 0.006, qPrintable(QString::number(loud(out, 7)))); // 片側あたり
    }

    // 元の合計より、ほとんど大きくならない
    void keepsTheSize()
    {
        SongJoiner joiner(at("e.json"));
        joiner.open(QStringLiteral("x"), {}, {source("丙.mp3"), source("丁.mp3"), source("丙.mp3")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        QCOMPARE(joiner.total(), 2); // 同じ曲は 1 度だけ読む
        QCOMPARE(joiner.clips().size(), 3);
        QCOMPARE(joiner.formatFor({}), QStringLiteral("mp3"));
        const int rate = joiner.bitrateFor({});
        QVERIFY2(rate >= 80 && rate <= 96, qPrintable(QString::number(rate)));
        for (const char *format : {"mp3", "aac", "opus", "vorbis", "wav"}) {
            const QString out = at("つなぎ.") + EncodePlan::format(QString::fromLatin1(format)).suffix;
            QCOMPARE(saveAndWait(joiner, {{QStringLiteral("format"), QString::fromLatin1(format)}}, out), QString());
        }
        QVERIFY(QFileInfo(at("つなぎ.mp3")).size() < joiner.originalSize() * 1.2);
    }

    void remembers()
    {
        const QList<SongJoiner::Source> songs{source("甲.flac"), source("乙.flac")};
        {
            SongJoiner joiner(at("f.json"));
            joiner.open(QStringLiteral("x"), {}, songs);
            QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
            QVERIFY(!joiner.touched());
            joiner.add({QUrl::fromLocalFile(at("丁.mp3"))});
            QTRY_COMPARE_WITH_TIMEOUT(joiner.clips().size(), 3, 20000);
            joiner.set(id(joiner, 1), QStringLiteral("gap"), 4);
            joiner.swap(id(joiner, 2), -1);
            joiner.undo();
            QVERIFY(joiner.canRedo());
            joiner.remove(id(joiner, 0));
        }
        SongJoiner again(at("f.json"));
        again.open(QStringLiteral("x"), {}, songs);
        QTRY_VERIFY_WITH_TIMEOUT(again.ready(), 20000);
        QCOMPARE(again.clips().size(), 2);
        QCOMPARE(again.clips().at(0).toMap().value(QStringLiteral("gap")).toDouble(), 4.0);
        again.reset();
        QCOMPARE(again.clips().size(), 2);
        QCOMPARE(again.length(), 10.0);
        again.undo();
        // 並びの曲が変わっていたら、作り直す
        again.open(QStringLiteral("x"), {}, {source("乙.flac"), source("甲.flac"), source("丙.mp3")});
        QTRY_VERIFY_WITH_TIMEOUT(again.ready(), 20000);
        QCOMPARE(again.clips().size(), 3);
        QVERIFY(!again.touched());
    }

    void neverTouchesTheOriginals()
    {
        QFile::remove(at("壊.mp3"));
        QFile broken(at("壊.mp3"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("not a song");
        broken.close();
        SongJoiner joiner(at("g.json"));
        QSignalSpy failed(&joiner, &SongJoiner::failed);
        joiner.open(QStringLiteral("x"), {}, {source("甲.flac"), source("壊.mp3"), source("乙.flac")});
        QTRY_VERIFY_WITH_TIMEOUT(joiner.ready(), 20000);
        QCOMPARE(joiner.clips().size(), 2); // 読めない曲は外す
        QCOMPARE(failed.size(), 1);
        const qint64 size = QFileInfo(at("乙.flac")).size();
        QVERIFY(saveAndWait(joiner, {}, at("乙.flac")).contains(QStringLiteral("上書きしません")));
        QCOMPARE(QFileInfo(at("乙.flac")).size(), size);
        joiner.save({}, QUrl::fromLocalFile(at("途中.flac")));
        joiner.stopSaving();
        QVERIFY(!joiner.saving());
        QCOMPARE(QDir(m_dir.path()).entryList({QStringLiteral(".*part")}, QDir::Files | QDir::Hidden).size(), 0);
        joiner.setEven(true, -16);
        joiner.save({}, QUrl::fromLocalFile(at("途中.flac"))); // 測っている間に閉じる
        joiner.close();
        QVERIFY(!joiner.saving());
        QTest::qWait(200);
        QVERIFY(!QFile::exists(at("途中.flac")));
    }
};

QTEST_GUILESS_MAIN(SongJoinerTest)
#include "tst_SongJoiner.moc"
