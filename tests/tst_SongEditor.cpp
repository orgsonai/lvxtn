#include "EncodePlan.h"
#include "SongEditor.h"

#include <QDir>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

class SongEditorTest : public QObject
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
    static QList<qint16> samples(const QString &path)
    {
        const QByteArray raw = run(QStringLiteral("ffmpeg"), {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-i"), path,
                                   QStringLiteral("-f"), QStringLiteral("s16le"), QStringLiteral("-ac"), QStringLiteral("1"), QStringLiteral("-")});
        const auto *data = reinterpret_cast<const qint16 *>(raw.constData());
        return QList<qint16>(data, data + raw.size() / 2);
    }
    static QString saveAndWait(SongEditor &editor, const QVariantMap &options, const QString &to)
    {
        QSignalSpy saved(&editor, &SongEditor::saved);
        QSignalSpy failed(&editor, &SongEditor::failed);
        editor.save(options, QUrl::fromLocalFile(to));
        for (int i = 0; i < 300 && saved.isEmpty() && failed.isEmpty(); ++i)
            QTest::qWait(50);
        if (!failed.isEmpty())
            return failed.first().first().toString();
        return saved.isEmpty() ? QStringLiteral("時間切れ") : QString();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("lvxtn-test-cut"));
        QSettings().clear();
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        // 440 Hz が 12 秒。頭の 4 秒は小さい
        run(QStringLiteral("ffmpeg"), {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
             QStringLiteral("aevalsrc='(0.05+0.35*gte(t,4))*sin(2*PI*440*t)':s=44100:d=12"), QStringLiteral("-sample_fmt"), QStringLiteral("s16"),
             QStringLiteral("-metadata"), QStringLiteral("title=朝"), QStringLiteral("-metadata"), QStringLiteral("LYRICS=[00:01.00]夜明け"), at("曲.flac")});
        QVERIFY(QFile::exists(at("曲.flac")));
    }

    void cutsAndJoins()
    {
        SongEditor editor(at("cuts.json"));
        editor.open(at("曲.flac"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        QVERIFY(std::abs(editor.length() - 12) < 0.001);
        QCOMPARE(editor.previewFile(), at("曲.flac")); // 何もしていなければ、元の曲

        editor.remove(6.0, 8.001); // 440 Hz の 1 周 2.27 ミリ秒に合わない所
        QCOMPARE(editor.cuts().size(), 1);
        const QVariantMap cut = editor.cuts().first().toMap();
        QVERIFY(cut.value(QStringLiteral("joined")).toBool());
        QVERIFY(cut.value(QStringLiteral("match")).toDouble() > 0.98);
        QVERIFY(editor.previewFile().isEmpty());

        QSignalSpy ready(&editor, &SongEditor::prepared);
        editor.prepare();
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 20000);
        QVERIFY(QFile::exists(editor.previewFile()));

        QCOMPARE(saveAndWait(editor, {{QStringLiteral("format"), QStringLiteral("flac")}}, at("切.flac")), QString());
        const QList<qint16> got = samples(at("切.flac"));
        QVERIFY2(std::abs(double(got.size()) / 44100 - editor.resultLength()) < 0.0005, qPrintable(QString::number(double(got.size()) / 44100)));
        // つなぎ目で波が崩れない: 隣どうしの差が、440 Hz・0.4 の正弦波で出る最大（822）を大きく越えず、振れ幅も落ちない
        int jump = 0;
        for (qsizetype i = 44100 * 5; i < 44100 * 7; ++i)
            jump = std::max(jump, std::abs(got[i] - got[i - 1]));
        QVERIFY2(jump < 870, qPrintable(QString::number(jump)));
        for (qsizetype i = qsizetype(44100 * 5.9); i < qsizetype(44100 * 6.1); i += 110) {
            int peak = 0;
            for (qsizetype j = i; j < i + 110; ++j)
                peak = std::max(peak, std::abs(int(got[j])));
            QVERIFY2(peak > 12300, qPrintable(QStringLiteral("%1: %2").arg(i).arg(peak)));
        }
        const QByteArray tags = run(QStringLiteral("ffprobe"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
                                                               QStringLiteral("format_tags:stream=sample_fmt"), at("切.flac")});
        QVERIFY2(tags.contains("朝") && !tags.contains("夜明け") && tags.contains("sample_fmt=s16\n"), tags.constData());
        // 切っていない所は、1 つの違いも無い
        const QList<qint16> original = samples(at("曲.flac"));
        for (qsizetype i = 0; i < qsizetype(44100 * 5.9); ++i)
            QCOMPARE(got[i], original[i]);
    }

    void undoesAndRemembers()
    {
        {
            SongEditor editor(at("cuts.json"));
            editor.open(at("曲.flac"));
            QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
            editor.reset();
            QVERIFY(!editor.touched());
            editor.keep(2, 10);
            QVERIFY(std::abs(editor.resultLength() - 8) < 1e-6);
            editor.set(QStringLiteral("fadeIn"), 1.0);
            editor.set(QStringLiteral("fadeIn"), 1.5); // 引いている間は 1 回
            editor.undo();
            QCOMPARE(editor.options().value(QStringLiteral("fadeIn")).toDouble(), 0.0);
            QCOMPARE(editor.cuts().size(), 2);
            editor.redo();
            QCOMPARE(editor.options().value(QStringLiteral("fadeIn")).toDouble(), 1.5);
            QSignalSpy failed(&editor, &SongEditor::failed);
            editor.remove(1, 11);
            QCOMPARE(failed.size(), 1); // 全部は消せない
            QCOMPARE(editor.cuts().size(), 2);
            editor.restore(0);
            QCOMPARE(editor.cuts().size(), 1);
            editor.undo();
        }
        SongEditor again(at("cuts.json"));
        again.open(at("曲.flac"));
        QTRY_VERIFY_WITH_TIMEOUT(again.ready(), 20000);
        QCOMPARE(again.cuts().size(), 2);
        QCOMPARE(again.options().value(QStringLiteral("fadeIn")).toDouble(), 1.5);
        again.reset();
    }

    // 1 回目はほかを全部消し、2 回目からは、消した所から足していく
    void keepsSeveralRanges()
    {
        SongEditor editor(at("keep.json"));
        editor.open(at("曲.flac"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        editor.set(QStringLiteral("align"), false);
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
        QVERIFY(editor.keep(1, 3)); // 1〜3
        QVERIFY(near(editor.resultLength(), 2));
        QVERIFY(editor.keep(8, 6)); // 逆に引いても同じ。1〜3 と 6〜8
        QVERIFY(near(editor.resultLength(), 4));
        QCOMPARE(editor.cuts().size(), 3);
        QVERIFY(!editor.keep(6.5, 7)); // もう残っている
        QVERIFY(near(editor.resultLength(), 4));
        QVERIFY(editor.keep(2, 4)); // はみ出した分だけ増える
        QVERIFY(near(editor.resultLength(), 5));
        editor.undo();
        QVERIFY(near(editor.resultLength(), 4));
        // 消した中の一部を残す
        editor.reset();
        editor.set(QStringLiteral("align"), false);
        editor.remove(2, 10);
        QVERIFY(editor.keep(4, 5));
        QVERIFY(near(editor.resultLength(), 5));
        editor.reset();
    }

    // 小さい頭を消した後の大きさで決める
    void setsLevelAfterCutting()
    {
        SongEditor editor(at("cuts.json"));
        editor.open(at("曲.flac"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        editor.remove(0, 4);
        editor.set(QStringLiteral("level"), QStringLiteral("target"));
        editor.set(QStringLiteral("levelAt"), -20);
        for (const char *format : {"flac", "mp3", "opus", "aac"}) {
            const QString out = at("大きさ.") + QString::fromLatin1(format == QByteArray("aac") ? "m4a" : format);
            QCOMPARE(saveAndWait(editor, {{QStringLiteral("format"), QString::fromLatin1(format)}}, out), QString());
            const auto track = MediaInfo::parseLoudness(run(QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(out), true));
            QVERIFY(track);
            QVERIFY2(std::abs(track->lufs + 20) < 0.4, qPrintable(QString::fromLatin1(format) + QString::number(track->lufs)));
            const auto info = MediaInfo::parseProbe(run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(out)));
            QVERIFY(info && std::abs(info->duration - 8) < 0.1);
            QCOMPARE(info->title, QStringLiteral("朝"));
        }
        QVERIFY(editor.loudness().isValid());
    }

    // 元より大きくしない
    void keepsTheQuality()
    {
        const auto encode = [&](const char *name, const QStringList &how) {
            run(QStringLiteral("ffmpeg"), QStringList{QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-i"), at("曲.flac")} + how
                    + QStringList{at(name)});
        };
        encode("低.mp3", {QStringLiteral("-b:a"), QStringLiteral("64k")});
        encode("低.opus", {QStringLiteral("-b:a"), QStringLiteral("48k"), QStringLiteral("-vbr"), QStringLiteral("off")});
        encode("細.wav", {QStringLiteral("-c:a"), QStringLiteral("pcm_s24le")});
        const auto rate = [](SongEditor &editor, const char *format) {
            return editor.bitrateFor({{QStringLiteral("format"), QString::fromLatin1(format)}});
        };
        SongEditor editor(at("rate.json"));
        editor.open(at("低.mp3"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        QCOMPARE(rate(editor, ""), 64);
        QCOMPARE(rate(editor, "aac"), 64);
        QCOMPARE(rate(editor, "flac"), 0);
        QCOMPARE(editor.bitrateFor({{QStringLiteral("format"), QStringLiteral("mp3")}, {QStringLiteral("bitrate"), 192}}), 192);
        // 前に選んだ形式があっても、元と同じから始める
        QCOMPARE(editor.saveOptions(), (QVariantMap{{QStringLiteral("format"), QString()}, {QStringLiteral("bitrate"), 0}}));
        editor.remove(6, 12);
        for (const char *format : {"mp3", "aac", "opus", "vorbis"}) {
            const QString out = at("半分.") + EncodePlan::format(QString::fromLatin1(format)).suffix;
            QCOMPARE(saveAndWait(editor, {{QStringLiteral("format"), QString::fromLatin1(format)}}, out), QString());
            QVERIFY2(QFileInfo(out).size() < QFileInfo(at("低.mp3")).size() * 0.7, format);
        }
        // 選べる一番小さい音質でも、どの形式も作れて、半分のものより小さい
        for (const char *name : {"mp3", "aac", "opus", "vorbis"}) {
            const EncodePlan::Format &format = EncodePlan::format(QString::fromLatin1(name));
            const QString out = at("最小.") + format.suffix;
            QCOMPARE(saveAndWait(editor, {{QStringLiteral("format"), format.id}, {QStringLiteral("bitrate"), format.bitrates.first()}}, out), QString());
            QVERIFY2(QFileInfo(out).size() <= QFileInfo(at("半分.") + format.suffix).size(), name);
        }
        editor.open(at("低.opus"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        QVERIFY2(std::abs(rate(editor, "") - 48) <= 4, qPrintable(QString::number(rate(editor, ""))));
        QCOMPARE(rate(editor, "mp3") <= 56, true);
        editor.open(at("曲.flac")); // 圧縮していないものからは、形式の最初の値
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        QCOMPARE(rate(editor, "mp3"), 256);
        // 音量を変えても、細かさは元のまま
        const auto bits = [](const QString &path) {
            return MediaInfo::parseProbe(run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(path))).value_or(MediaInfo()).bits;
        };
        editor.set(QStringLiteral("level"), QStringLiteral("shift"));
        editor.set(QStringLiteral("levelBy"), 3);
        QCOMPARE(saveAndWait(editor, {}, at("音量.flac")), QString());
        QCOMPARE(bits(at("音量.flac")), 16);
        editor.reset();
        editor.open(at("細.wav"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        QCOMPARE(saveAndWait(editor, {}, at("細2.wav")), QString());
        QCOMPARE(bits(at("細2.wav")), 24);
    }

    void neverTouchesTheOriginal()
    {
        SongEditor editor(at("cuts.json"));
        editor.open(at("曲.flac"));
        QTRY_VERIFY_WITH_TIMEOUT(editor.ready(), 20000);
        const qint64 size = QFileInfo(at("曲.flac")).size();
        QVERIFY(!saveAndWait(editor, {}, at("曲.flac")).isEmpty());
        QCOMPARE(QFileInfo(at("曲.flac")).size(), size);
        QVERIFY(editor.suggested({}).toLocalFile().endsWith(QStringLiteral(".flac")));
        QVERIFY(editor.suggested({}).toLocalFile() != at("曲.flac"));
        // 途中でやめると、何も残らない
        editor.save({{QStringLiteral("format"), QStringLiteral("opus")}}, QUrl::fromLocalFile(at("やめる.opus")));
        editor.stopSaving();
        QVERIFY(!editor.saving());
        QVERIFY(QDir(m_dir.path()).entryList({QStringLiteral("*やめる*")}, QDir::Files | QDir::Hidden).isEmpty());
        // 読めないもの
        QSignalSpy failed(&editor, &SongEditor::failed);
        editor.open(at("無い.flac"));
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 10000);
        QVERIFY(editor.path().isEmpty());
    }
};

QTEST_GUILESS_MAIN(SongEditorTest)
#include "tst_SongEditor.moc"
