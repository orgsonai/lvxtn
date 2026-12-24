#include "EncodePlan.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace EncodePlan;

namespace {

Source song(const QString &path, const char *codec = "flac", double gain = 0)
{
    Source s;
    s.path = path;
    s.info.codec = QString::fromLatin1(codec);
    s.info.hasAudio = true;
    s.info.title = QStringLiteral("朝");
    s.info.duration = 250;
    s.gain = gain;
    return s;
}

void touch(const QString &path)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
}

} // namespace

class EncodePlanTest : public QObject
{
    Q_OBJECT

private slots:
    // 下の 2 つは ffmpeg 9.1 が実際に返した文字
    void readsLoudness()
    {
        const auto t = MediaInfo::parseLoudness(
            "\n  Integrated loudness:\n    I:         -27.8 LUFS\n    Threshold: -37.8 LUFS\n\n  Loudness range:\n"
            "    LRA:         0.0 LU\n    LRA low:   -27.8 LUFS\n    LRA high:  -27.8 LUFS\n\n  True peak:\n"
            "    Peak:      -27.1 dBFS\n");
        QVERIFY(t.has_value());
        QCOMPARE(t->lufs, -27.8);
        QCOMPARE(t->truePeak, -27.1);

        const auto silent = MediaInfo::parseLoudness(
            "  Integrated loudness:\n    I:         -70.0 LUFS\n  True peak:\n    Peak:       -inf dBFS\n");
        QVERIFY(silent.has_value());
        QVERIFY(std::isinf(silent->truePeak));
        QVERIFY(!MediaInfo::parseLoudness("Error opening input").has_value());
    }

    void readsProbe()
    {
        const auto info = MediaInfo::parseProbe(
            R"({"streams":[{"codec_name":"opus","codec_type":"audio","disposition":{"attached_pic":0},)"
            R"("tags":{"encoder":"libopus","TITLE":"港","artist":"誰か"}},)"
            R"({"codec_name":"mjpeg","codec_type":"video","disposition":{"attached_pic":1}}],)"
            R"("format":{"duration":"6.006500"}})");
        QVERIFY(info.has_value());
        QCOMPARE(info->title, QStringLiteral("港"));
        QCOMPARE(info->artist, QStringLiteral("誰か"));
        QCOMPARE(info->duration, 6.0065);
        QVERIFY(info->hasCover);
        QVERIFY(!info->hasVideo);
        QVERIFY(!MediaInfo::parseProbe("{}").has_value());
    }

    void readsProgress()
    {
        QCOMPARE(MediaInfo::parseProgress("out_time_us=1500000\nprogress=continue\nout_time_us=3000000\n").value(), 3.0);
        QVERIFY(!MediaInfo::parseProgress("out_time_us=30").has_value());
        QVERIFY(!MediaInfo::parseProgress("out_time_us=N/A\n").has_value());
    }

    void names()
    {
        Source s = song(QStringLiteral("/曲/a.b.flac"));
        QCOMPARE(fileName(s, 3, 12, QStringLiteral("{番号} {曲名}")), QStringLiteral("03 朝"));
        QCOMPARE(fileName(s, 3, 120, QStringLiteral("{番号}")), QStringLiteral("003"));
        s.info.title = QStringLiteral("../x/{番号}");
        QVERIFY(!fileName(s, 1, 1, QStringLiteral("{曲名}")).contains(QLatin1Char('/')));
        QVERIFY(fileName(s, 1, 1, QStringLiteral("{曲名}")).endsWith(QStringLiteral("{番号}")));
        s.info.title.clear();
        QCOMPARE(fileName(s, 1, 1, QStringLiteral("{曲名}")), QStringLiteral("a.b"));
        QCOMPARE(fileName(s, 1, 1, QStringLiteral("{歌手}")), QStringLiteral("a.b"));
        s.info.title = QString(300, QChar(0x3042));
        QVERIFY(fileName(s, 1, 1, QStringLiteral("{曲名}")).toUtf8().size() <= 220);
    }

    void neverWritesOverTheOriginal()
    {
        QTemporaryDir dir;
        const QString original = dir.filePath(QStringLiteral("朝.flac"));
        touch(original);
        Settings settings;
        settings.directory = dir.path();
        settings.nameTemplate = QStringLiteral("{曲名}");
        settings.existing = Existing::Overwrite;
        const Plan plan = make({song(original)}, settings);
        QCOMPARE(plan.jobs.size(), 1);
        QCOMPARE(QFileInfo(plan.jobs[0].output).fileName(), QStringLiteral("朝 (2).flac"));
        QVERIFY(!plan.jobs[0].arguments.last().endsWith(QStringLiteral("朝.flac")));
    }

    void sameNames()
    {
        QTemporaryDir dir;
        touch(dir.filePath(QStringLiteral("朝.mp3")));
        Settings settings;
        settings.format = QStringLiteral("mp3");
        settings.directory = dir.path();
        settings.nameTemplate = QStringLiteral("{曲名}");
        const QList<Source> two{song(QStringLiteral("/a.flac")), song(QStringLiteral("/b.flac"))};

        Plan plan = make(two, settings);
        QCOMPARE(plan.existing, 2);
        QCOMPARE(QFileInfo(plan.jobs[0].output).fileName(), QStringLiteral("朝 (2).mp3"));
        QCOMPARE(QFileInfo(plan.jobs[1].output).fileName(), QStringLiteral("朝 (3).mp3"));

        settings.existing = Existing::Overwrite;
        plan = make(two, settings);
        QCOMPARE(QFileInfo(plan.jobs[0].output).fileName(), QStringLiteral("朝.mp3"));
        QCOMPARE(QFileInfo(plan.jobs[1].output).fileName(), QStringLiteral("朝 (2).mp3"));

        settings.existing = Existing::Skip;
        QCOMPARE(make(two, settings).skipped, 2);
    }

    void arguments()
    {
        Settings settings;
        settings.directory = QStringLiteral("/tmp/出力");
        settings.format = QStringLiteral("mp3");
        Source s = song(QStringLiteral("/曲/a.opus"), "opus", -3.5);
        s.info.hasCover = true;
        const Plan plan = make({s}, settings);
        const QString line = plan.jobs[0].arguments.join(QLatin1Char(' '));
        QVERIFY(line.contains(QStringLiteral("-af volume=-3.50dB")));
        QVERIFY(line.contains(QStringLiteral("-map_metadata 0 -map_metadata:g 0:s:a:0")));
        QVERIFY(line.contains(QStringLiteral("-c:a libmp3lame -b:a 256k")));
        QVERIFY(line.contains(QStringLiteral("attached_pic")));
        QVERIFY(line.endsWith(QStringLiteral(".part")));
        QCOMPARE(plan.lossyAgain, 1);

        settings.applyGain = false;
        QVERIFY(!make({s}, settings).jobs[0].arguments.contains(QStringLiteral("-af")));
    }

    void copiesWhenNothingChanges()
    {
        Settings settings;
        settings.directory = QStringLiteral("/tmp/出力");
        settings.copyUnchanged = true;
        QVERIFY(make({song(QStringLiteral("/曲/a.flac"))}, settings).jobs[0].arguments.isEmpty());
        QVERIFY(!make({song(QStringLiteral("/曲/a.flac"), "flac", 2)}, settings).jobs[0].arguments.isEmpty());
        QVERIFY(!make({song(QStringLiteral("/曲/a.mp3"), "mp3")}, settings).jobs[0].arguments.isEmpty());
    }

    void videosAndSilentFiles()
    {
        Settings settings;
        settings.directory = QStringLiteral("/tmp/出力");
        Source movie = song(QStringLiteral("/a.mp4"), "aac");
        movie.info.hasVideo = true;
        QCOMPARE(make({movie}, settings).jobs.size(), 1);
        settings.takeAudioFromVideo = false;
        QCOMPARE(make({movie}, settings).skipped, 1);
        movie.info.hasAudio = false;
        settings.takeAudioFromVideo = true;
        QCOMPARE(make({movie}, settings).skipped, 1);
    }
};

QTEST_GUILESS_MAIN(EncodePlanTest)
#include "tst_EncodePlan.moc"
