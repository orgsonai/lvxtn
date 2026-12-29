#include "EncodePlan.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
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

    void mendsBrokenNames()
    {
        const QString name = QStringLiteral("【東方】メドレー 表");
        const QByteArray sjis = QByteArray::fromHex("8179938c95fb817a83818368838c815b20955c");
        QCOMPARE(MediaInfo::mend(QString::fromLatin1(name.toUtf8())), name);
        QCOMPARE(MediaInfo::mend(QString::fromLatin1(sjis)), name);
        QCOMPARE(MediaInfo::text(sjis), name);
        for (const char *plain : {"Björk", "Véronique été", "Ångström", "Plain", "東方", "Don\xc2\x92t"})
            QCOMPARE(MediaInfo::mend(QString::fromUtf8(plain)), QString::fromUtf8(plain));
        QByteArray inside = sjis;
        inside.replace("\\", "\\\\");
        const auto info = MediaInfo::parseProbe("{\"streams\":[{\"codec_type\":\"audio\"}],\"format\":{\"tags\":{\"title\":\"" + inside + "\",\"artist\":\"A\"}}}");
        QVERIFY(info.has_value());
        QCOMPARE(info->title, name);
        QCOMPARE(info->artist, QStringLiteral("A"));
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

    void redrawsMovies()
    {
        // ffmpeg 9.1 が、この形で「a'b:c,[d];e\\f」というフォルダを読めることを確かめてある
        QCOMPARE(filterPath(QStringLiteral("/a'b:c,[d];e\\f")), QStringLiteral("/a\\\\\\'b\\\\:c\\,\\[d\\]\\;e\\\\\\\\f"));
        Source movie = song(QStringLiteral("/動画/a.mp4"), "aac");
        movie.info.hasVideo = true;
        Settings settings;
        settings.directory = QStringLiteral("/無い場所");
        settings.movies = Movies::Convert;
        const auto filter = [&] {
            const QStringList a = make({movie}, settings).jobs.value(0).arguments;
            return a.value(a.indexOf(QStringLiteral("-vf")) + 1);
        };
        QVERIFY(filter().startsWith(QLatin1String("scale=")));
        settings.movieShader = QStringLiteral("/x/film.glsl");
        QCOMPARE(filter(), QStringLiteral("libplacebo=w='2*round(iw*min(2,max(1,2160/min(iw,ih)))/2)':"
                                          "h='2*round(ih*min(2,max(1,2160/min(iw,ih)))/2)':range=limited:custom_shader_path=/x/film.glsl"));
        settings.movieHeight = 1080;
        QVERIFY(filter().contains(QLatin1String("w='2*round(iw*min(2,1080/min(iw,ih))/2)'")));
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

    void moviesStayMovies()
    {
        Settings settings;
        settings.directory = QStringLiteral("/無い");
        settings.movies = Movies::Convert;
        Source movie = song(QStringLiteral("/海.mkv"), "opus");
        movie.info.hasVideo = true;
        movie.info.hasAudio = false; // 音が無くても変換する
        movie.info.subtitles = {QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("subrip")};
        Plan plan = make({movie, song(QStringLiteral("/a.flac"))}, settings);
        QCOMPARE(plan.jobs.size(), 2);
        QCOMPARE(plan.movies, 1);
        QCOMPARE(plan.lostSubtitles, 1); // 絵の字幕は MP4 に入らない
        QVERIFY(plan.jobs[0].movie && !plan.jobs[1].movie);
        QVERIFY(plan.jobs[0].output.endsWith(QStringLiteral(".mp4")));
        QVERIFY(plan.jobs[0].arguments.join(QLatin1Char(' ')).contains(QStringLiteral("-map 0:s:1 -c:s:0 mov_text")));
        settings.movieContainer = QStringLiteral("webm"); // H.264 は入れられないので、入れられる形式に替わる
        QVERIFY(make({movie}, settings).jobs[0].arguments.contains(QStringLiteral("libvpx-vp9")));
        settings.movieContainer = QStringLiteral("mkv");
        plan = make({movie}, settings);
        QCOMPARE(plan.lostSubtitles, 0);
        QVERIFY(plan.jobs[0].arguments.contains(QStringLiteral("libx264")));
    }

    // 本物の ffmpeg で、入れ物と映像の形式を全部通す
    void moviesReallyConvert_data()
    {
        QTest::addColumn<QString>("box");
        QTest::addColumn<QString>("codec");
        for (const Container &c : containers()) {
            for (const QString &codec : c.codecs)
                QTest::addRow("%s %s", qPrintable(c.id), qPrintable(codec)) << c.id << codec;
        }
    }
    void moviesReallyConvert()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        QFETCH(QString, box);
        QFETCH(QString, codec);
        const auto run = [](const QString &program, const QStringList &arguments) {
            QProcess p;
            p.start(program, arguments);
            p.waitForFinished(60000);
            return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
        };
        static QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("元 1.mkv"));
        if (!QFileInfo::exists(source)) {
            QFile srt(dir.filePath(QStringLiteral("s.srt")));
            QVERIFY(srt.open(QIODevice::WriteOnly));
            srt.write("1\n00:00:00,000 --> 00:00:01,000\nこんにちは\n");
            srt.close();
            QFile chapters(dir.filePath(QStringLiteral("c.txt")));
            QVERIFY(chapters.open(QIODevice::WriteOnly));
            chapters.write(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=500\ntitle=a\n"
                           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=500\nEND=1000\ntitle=b\n");
            chapters.close();
            // 縦が 2 で割り切れず、音は 5.1ch と 2ch の 2 本
            QCOMPARE(run(QStringLiteral("ffmpeg"),
                         {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                          QStringLiteral("-i"), QStringLiteral("testsrc2=s=322x241:r=10:d=1"), QStringLiteral("-f"),
                          QStringLiteral("lavfi"), QStringLiteral("-i"),
                          QStringLiteral("anoisesrc=d=1:a=0.1,aformat=channel_layouts=5.1(side)"), QStringLiteral("-f"),
                          QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=d=1"), QStringLiteral("-i"),
                          srt.fileName(), QStringLiteral("-i"), chapters.fileName(), QStringLiteral("-map"), QStringLiteral("0"),
                          QStringLiteral("-map"), QStringLiteral("1"), QStringLiteral("-map"), QStringLiteral("2"),
                          QStringLiteral("-map"), QStringLiteral("3"), QStringLiteral("-map_chapters"), QStringLiteral("4"),
                          QStringLiteral("-c:v"), QStringLiteral("ffv1"), QStringLiteral("-c:a"), QStringLiteral("flac"),
                          QStringLiteral("-c:s"), QStringLiteral("srt"), source}),
                     QString());
        }
        Settings settings;
        settings.directory = dir.path();
        settings.movies = Movies::Convert;
        settings.movieContainer = box;
        settings.movieCodec = codec;
        settings.movieHeight = 120;
        const auto info = MediaInfo::parseProbe(run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(source)).toUtf8());
        QVERIFY(info);
        QCOMPARE(info->subtitles, QStringList{QStringLiteral("subrip")});
        const Plan plan = make({Source{source, *info, -3}}, settings);
        QStringList arguments = plan.jobs[0].arguments;
        const QString errors = run(QStringLiteral("ffmpeg"), arguments);
        QVERIFY2(!errors.contains(QStringLiteral("rror")), qPrintable(errors));
        const QString out = run(QStringLiteral("ffprobe"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_chapters"), QStringLiteral("-show_entries"),
             QStringLiteral("stream=codec_type,codec_name,width,height"), QStringLiteral("-of"), QStringLiteral("compact"),
             plan.jobs[0].partial});
        QVERIFY2(out.contains(QStringLiteral("codec_name=%1|").arg(codec)), qPrintable(out));
        QVERIFY2(out.contains(QStringLiteral("height=120")), qPrintable(out));
        QCOMPARE(out.count(QStringLiteral("codec_type=audio")), 2);
        QCOMPARE(out.count(QStringLiteral("codec_type=subtitle")), 1);
        QCOMPARE(out.count(QStringLiteral("chapter|")), 2);
    }

    // 色の決まりが書かれていない動画を、別の決まりとみなされる大きさへ縮めても、色が変わらない
    void keepsColorWhenShrinking()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        const auto run = [](const QStringList &arguments, const QString &program = QStringLiteral("ffmpeg")) {
            QProcess p;
            p.start(program, arguments);
            p.waitForFinished(60000);
            return p.readAllStandardOutput();
        };
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("緑.mkv"));
        run(QStringLiteral("-v error -f lavfi -i color=c=0x00c000:s=1280x720:r=5:d=1,format=gbrp,scale=out_color_matrix=bt709:out_range=tv,"
                           "format=yuv420p,setparams=colorspace=unknown -c:v libx264 -crf 5").split(QLatin1Char(' ')) << path);
        const auto info = MediaInfo::parseProbe(run(MediaInfo::probeArguments(path), QStringLiteral("ffprobe")));
        QVERIFY(info);
        QCOMPARE(info->assumedColor, QStringLiteral("bt709"));
        Settings settings;
        settings.directory = dir.path();
        settings.movies = Movies::Convert;
        settings.movieHeight = 240;
        const Plan plan = make({Source{path, *info}}, settings);
        run(plan.jobs[0].arguments);
        const auto after = MediaInfo::parseProbe(run(MediaInfo::probeArguments(plan.jobs[0].partial), QStringLiteral("ffprobe")));
        QVERIFY(after && after->hasVideo);
        QCOMPARE(after->assumedColor, QString()); // 書いてある
        const QByteArray dot = run({QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), plan.jobs[0].partial,
                                    QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"), QStringLiteral("scale=1:1,format=rgb24"),
                                    QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-")});
        QCOMPARE(dot.size(), 3);
        QVERIFY2(uchar(dot[0]) < 6 && std::abs(int(uchar(dot[1])) - 192) < 6 && uchar(dot[2]) < 6, dot.toHex());
    }

    // H.264 にする時だけ、HDR を普通の明るさに直す
    void hdrBecomesOrdinary_data()
    {
        QTest::addColumn<QString>("codec");
        QTest::addColumn<QString>("transfer");
        QTest::addRow("h264 pq") << QStringLiteral("h264") << QStringLiteral("smpte2084");
        QTest::addRow("h264 hlg") << QStringLiteral("h264") << QStringLiteral("arib-std-b67");
        QTest::addRow("hevc pq") << QStringLiteral("hevc") << QStringLiteral("smpte2084");
        QTest::addRow("av1 pq") << QStringLiteral("av1") << QStringLiteral("smpte2084");
    }
    void hdrBecomesOrdinary()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        QFETCH(QString, codec);
        QFETCH(QString, transfer);
        const auto run = [](const QString &program, const QStringList &arguments) {
            QProcess p;
            p.start(program, arguments);
            p.waitForFinished(60000);
            return p.readAllStandardOutput() + p.readAllStandardError();
        };
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("hdr.mkv"));
        QCOMPARE(run(QStringLiteral("ffmpeg"),
                     QStringLiteral("-v error -f lavfi -i testsrc2=s=320x240:r=5:d=1,format=yuv420p10le -c:v libx265 -x265-params "
                                    "log-level=error:colorprim=bt2020:transfer=%1:colormatrix=bt2020nc")
                             .arg(transfer).split(QLatin1Char(' ')) << source),
                 QByteArray());
        const auto info = MediaInfo::parseProbe(run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(source)));
        QVERIFY(info);
        QCOMPARE(info->hdr, transfer);
        Settings settings;
        settings.directory = dir.path();
        settings.movies = Movies::Convert;
        settings.movieCodec = codec;
        const Plan plan = make({Source{source, *info}}, settings);
        const QByteArray log = run(QStringLiteral("ffmpeg"), plan.jobs[0].arguments);
        QVERIFY2(!log.contains("rror"), log);
        const auto after = MediaInfo::parseProbe(run(QStringLiteral("ffprobe"), MediaInfo::probeArguments(plan.jobs[0].partial)));
        QVERIFY(after && after->hasVideo);
        QCOMPARE(after->hdr, codec == QLatin1String("h264") ? QString() : transfer);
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

        settings.level = Level::Keep;
        QVERIFY(!make({s}, settings).jobs[0].arguments.contains(QStringLiteral("-af")));
    }

    // 音質は曲ごとに、元に合わせる
    void matchesTheSource()
    {
        Settings settings;
        settings.format = QStringLiteral("mp3");
        const auto rate = [&](const char *codec, int bitrate, int bits = 0) {
            Source s = song(QStringLiteral("/曲/a.x"), codec);
            s.info.bitrate = bitrate;
            s.info.bits = bits;
            const QStringList a = make({s}, settings).jobs[0].arguments;
            return a.value(a.indexOf(QStringLiteral("-b:a")) + 1);
        };
        QCOMPARE(rate("mp3", 64), QStringLiteral("64k"));
        QCOMPARE(rate("mp3", 320), QStringLiteral("320k"));
        QCOMPARE(rate("aac", 130), QStringLiteral("128k"));
        QCOMPARE(rate("aac", 320), QStringLiteral("256k")); // 別の形式なら、最初の値まで
        QCOMPARE(rate("flac", 900, 16), QStringLiteral("256k"));
        QCOMPARE(rate("mp3", 0), QStringLiteral("256k")); // 分からない
        settings.bitrate = 192; // 選んだ時は、そのとおり
        QCOMPARE(rate("mp3", 64), QStringLiteral("192k"));
    }

    // −16 に揃える: −10 の曲は 6 下げ、−22 の曲は 6 上げる
    void setsLevels()
    {
        Settings settings;
        settings.level = Level::Target;
        settings.levelAt = -16;
        Source s = song(QStringLiteral("/曲/a.flac"), "flac", 9); // 一覧の量は使わない
        s.loudness = Loudness::Track{-10, -0.5};
        QCOMPARE(levelFilter(s, settings), QStringLiteral("volume=-6.00dB"));
        s.loudness = Loudness::Track{-22, -9};
        QCOMPARE(levelFilter(s, settings), QStringLiteral("volume=6.00dB")); // 上げても -3 dB。抑えなくてよい
        s.loudness = Loudness::Track{-22, -4};
        QVERIFY(levelFilter(s, settings).startsWith(QStringLiteral("volume=6.00dB,alimiter=")));
        s.loudness = Loudness::Track{-200, -200}; // 無音
        QCOMPARE(levelFilter(s, settings), QString());
        s.loudness.reset();
        QCOMPARE(levelFilter(s, settings), QString());

        settings.level = Level::Shift;
        settings.levelBy = 3;
        QVERIFY(levelFilter(s, settings).startsWith(QStringLiteral("volume=3.00dB,alimiter=")));
        settings.levelBy = -3;
        QCOMPARE(levelFilter(s, settings), QStringLiteral("volume=-3.00dB"));
        settings.levelBy = 0;
        settings.copyUnchanged = true;
        QVERIFY(make({s}, settings).jobs[0].arguments.isEmpty()); // 何も変えないなら、写すだけ
        settings.levelBy = 1;
        QVERIFY(!make({s}, settings).jobs[0].arguments.isEmpty());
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
        settings.movies = Movies::Skip;
        QCOMPARE(make({movie}, settings).skipped, 1);
        movie.info.hasAudio = false;
        settings.movies = Movies::Audio;
        QCOMPARE(make({movie}, settings).skipped, 1);
    }
};

QTEST_GUILESS_MAIN(EncodePlanTest)
#include "tst_EncodePlan.moc"
