#include "Encoder.h"
#include "M3u.h"
#include "PlaylistModel.h"
#include "TaskPool.h"
#include "TrackCache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <memory>
#include <utility>

class PlaylistTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<TaskPool> m_pool;
    std::unique_ptr<TrackCache> m_cache;
    std::unique_ptr<PlaylistModel> m_list;

    QString at(const QString &name) const { return m_dir->filePath(name); }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static void write(const QString &path, const QByteArray &bytes)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    }

    QStringList names() const
    {
        QStringList result;
        for (const PlaylistModel::Entry &entry : m_list->entries())
            result << QFileInfo(entry.path).completeBaseName();
        return result;
    }

    // 調べ終わったことにした曲を置く。ffmpeg は動かさない
    void song(const QString &name, double lufs, double peak, const QString &album = {})
    {
        write(at(name), name.toUtf8());
        MediaInfo info;
        info.title = QFileInfo(name).completeBaseName();
        info.album = album;
        info.codec = QStringLiteral("flac");
        info.hasAudio = true;
        info.duration = 100;
        m_cache->setInfo(at(name), info);
        m_cache->setLoudness(at(name), {lufs, peak});
    }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void init()
    {
        QSettings().clear();
        m_dir = std::make_unique<QTemporaryDir>();
        m_pool = std::make_unique<TaskPool>();
        m_cache = std::make_unique<TrackCache>(QString());
        write(at(QStringLiteral("home/夜.m3u8")), "#EXTM3U\n");
        m_list = std::make_unique<PlaylistModel>(at(QStringLiteral("home")), m_pool.get(), m_cache.get());
        QVERIFY(m_list->load(at(QStringLiteral("home/夜.m3u8"))));
    }

    void cleanup()
    {
        m_list.reset();
        m_cache.reset();
        m_pool.reset();
    }

    // 設計書 §2 の例と同じ数
    void alignsToTheAverage()
    {
        song(QStringLiteral("朝.flac"), -8, -1);
        song(QStringLiteral("帰り道.flac"), -14, -6);
        song(QStringLiteral("港の灯.flac"), -20, -4);
        m_list->addPaths({at(QStringLiteral("朝.flac")), at(QStringLiteral("帰り道.flac")), at(QStringLiteral("港の灯.flac"))});
        QCOMPARE(m_list->playbackGain(0), 0.0); // 揃えていない間は動かさない
        m_list->setAlign(true);
        QCOMPARE(m_list->target(), -17.0);
        QCOMPARE(m_list->lowered(), 3.0);
        QCOMPARE(m_list->playbackGain(0), -9.0);
        QCOMPARE(m_list->playbackGain(1), -3.0);
        QCOMPARE(m_list->playbackGain(2), 3.0);

        m_list->select(1);
        m_list->alignToSelected();
        QCOMPARE(m_list->alignTo(), QStringLiteral("track"));
    }

    void movesAndKeepsWhatIsPlaying()
    {
        for (const char *name : {"a.flac", "b.flac", "c.flac", "d.flac"}) {
            song(QString::fromLatin1(name), -14, -5);
            m_list->addPaths({at(QString::fromLatin1(name))});
        }
        m_list->setCurrent(1);
        m_list->select(1);
        m_list->select(2, Qt::ShiftModifier);
        m_list->moveSelected(-1);
        QCOMPARE(names(), (QStringList{QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("a"), QStringLiteral("d")}));
        m_list->moveSelected(-1); // 端で止まり、順番は崩れない
        QCOMPARE(names().first(), QStringLiteral("b"));
        QCOMPARE(m_list->current(), 0);
        m_list->moveTo(0, 3);
        QCOMPARE(m_list->current(), 3);
        QCOMPARE(names().last(), QStringLiteral("b"));
        m_list->removeSelected(); // b と c
        QCOMPARE(names(), (QStringList{QStringLiteral("a"), QStringLiteral("d")}));
        QCOMPARE(m_list->current(), -1);
        m_list->saveNow();
        QVERIFY(read(m_list->file()).contains("a.flac"));
        QVERIFY(!read(m_list->file()).contains("b.flac"));
    }

    void findsDuplicates()
    {
        song(QStringLiteral("a.flac"), -14, -5);
        const QString a = at(QStringLiteral("a.flac"));
        m_list->addPaths({a, a});
        QCOMPARE(m_list->selectDuplicates(), 1);
        QCOMPARE(m_list->focusRow(), 1);
    }

    void doesNotTouchForeignFiles()
    {
        song(QStringLiteral("a.flac"), -14, -5);
        const QByteArray original = "#EXTM3U\n#EXT-X-OTHER:1\na.flac\nrtsp://example.com/x\n";
        write(at(QStringLiteral("よそ.m3u8")), original);
        QVERIFY(m_list->load(at(QStringLiteral("よそ.m3u8"))));
        QCOMPARE(m_list->count(), 1);
        m_list->addPaths({at(QStringLiteral("a.flac"))});
        m_list->saveNow();
        QCOMPARE(read(at(QStringLiteral("よそ.m3u8"))), original);
        QCOMPARE(m_list->file(), at(QStringLiteral("home/よそ.m3u8")));
        QCOMPARE(m_list->count(), 2);
    }

    void namedEncodeSettings()
    {
        Encoder *encoder = m_list->encoder();
        QVariantMap mine = encoder->settings();
        mine.insert(QStringLiteral("format"), QStringLiteral("opus"));
        mine.insert(QStringLiteral("bitrate"), 96.0); // 画面からは小数で来る
        mine.insert(QStringLiteral("onlySelected"), true);
        encoder->savePreset(QStringLiteral(" 車 "), mine);
        QCOMPARE(encoder->presets(), QStringList{QStringLiteral("車")});
        QCOMPARE(encoder->presetOf(mine), QStringLiteral("車"));
        QCOMPARE(encoder->presetOf(encoder->settings()), QString());
        const QVariantMap back = encoder->preset(QStringLiteral("車"));
        QCOMPARE(back.value(QStringLiteral("format")).toString(), QStringLiteral("opus"));
        QCOMPARE(back.value(QStringLiteral("bitrate")).toInt(), 96);
        QCOMPARE(back.value(QStringLiteral("onlySelected")).toBool(), false);
        // 前の版で残した設定
        QSettings().setValue(QStringLiteral("encodePresets"),
                             QVariantMap{{QStringLiteral("車"), QVariantMap{{QStringLiteral("takeAudioFromVideo"), false}}}});
        const QVariantMap old = encoder->preset(QStringLiteral("車"));
        QCOMPARE(old.value(QStringLiteral("movies")).toString(), QStringLiteral("skip"));
        QVERIFY(!old.contains(QStringLiteral("takeAudioFromVideo")));
        QCOMPARE(encoder->presetOf(old), QStringLiteral("車"));
        encoder->removePreset(QStringLiteral("車"));
        QVERIFY(encoder->presets().isEmpty());
    }

    void findsMovedSongs()
    {
        for (const char *name : {"旧/A/01.flac", "旧/B/01.flac", "旧/B/02.flac"}) {
            song(QString::fromUtf8(name), -14, -5);
            m_list->addPaths({at(QString::fromUtf8(name))});
        }
        QCOMPARE(m_list->missingCount(), 0);
        QVERIFY(QDir(m_dir->path()).rename(QStringLiteral("旧"), QStringLiteral("新")));
        for (const char *name : {"新/A/01.flac", "新/B/01.flac"})
            song(QString::fromUtf8(name), -14, -5);
        QVERIFY(QFile::remove(at(QStringLiteral("新/B/02.flac"))));
        m_list->recheck();
        QCOMPARE(m_list->missingCount(), 3);

        m_list->findMissing(QUrl::fromLocalFile(at(QStringLiteral("新"))));
        QVERIFY(m_list->searching());
        QTRY_VERIFY(!m_list->searching());
        QCOMPARE(m_list->missingCount(), 1);
        QCOMPARE(m_list->selectedCount(), 2);
        QCOMPARE(m_list->entries()[0].path, at(QStringLiteral("新/A/01.flac")));
        QCOMPARE(m_list->entries()[1].path, at(QStringLiteral("新/B/01.flac")));
        m_list->saveNow();
        QVERIFY(read(m_list->file()).contains("新/A/01.flac"));
    }

    // 本物の ffmpeg で、測る → 揃える → 変換 → もう一度測る
    void encodesForReal()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        for (const auto &[name, volume] : {std::pair{"大.flac", "-6dB"}, std::pair{"小.flac", "-26dB"}}) {
            const int code = QProcess::execute(
                QStringLiteral("ffmpeg"),
                {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                 QStringLiteral("-i"), QStringLiteral("sine=f=440:d=5,volume=") + QString::fromLatin1(volume),
                 at(QString::fromUtf8(name))});
            QCOMPARE(code, 0);
        }
        const QByteArray original = read(at(QStringLiteral("大.flac")));
        m_list->addPaths({at(QStringLiteral("大.flac")), at(QStringLiteral("小.flac"))});
        m_list->setAlign(true);
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->analyzing() && m_list->unmeasured() == 0, 20000);

        QVariantMap settings = m_list->encoder()->settings();
        settings.insert(QStringLiteral("directory"), at(QStringLiteral("出力")));
        settings.insert(QStringLiteral("nameTemplate"), QStringLiteral("{元の名前}"));
        m_list->encoder()->start(settings);
        QVERIFY(m_list->encoder()->running());
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->encoder()->running(), 20000);
        QCOMPARE(m_list->encoder()->finished(), 2);
        QCOMPARE(m_list->encoder()->progress(), 1.0);
        QCOMPARE(read(at(QStringLiteral("大.flac"))), original);
        QCOMPARE(QDir(at(QStringLiteral("出力"))).entryList(QDir::Files | QDir::Hidden).size(), 3); // 2 曲と m3u8

        QVERIFY(m_list->load(at(QStringLiteral("出力/夜.m3u8"))));
        QCOMPARE(m_list->count(), 2);
        m_list->measure();
        QTRY_VERIFY_WITH_TIMEOUT(m_list->unmeasured() == 0, 20000);
        QVERIFY(std::abs(m_list->entries()[0].loudness->lufs - m_list->entries()[1].loudness->lufs) < 0.3);
    }

    // 1 つのファイルを CUE シートで分け、曲ごとに測って変換する
    void cueToFiles()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        const auto run = [](const QString &program, const QStringList &arguments) {
            QProcess p;
            p.start(program, arguments);
            p.waitForFinished(20000);
            return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
        };
        const QString whole = at(QStringLiteral("盤/全部.flac"));
        QDir().mkpath(at(QStringLiteral("盤")));
        // 前の 4 秒は大きく、後ろの 6 秒は小さい。ジャケットも付ける
        QCOMPARE(run(QStringLiteral("ffmpeg"),
                     QStringLiteral("-v error -f lavfi -i sine=f=440:d=10,volume='if(lt(t,4),1,0.25)':eval=frame "
                                    "-f lavfi -i color=red:s=64x64:d=1:r=1 -map 0 -map 1 -c:v png -disposition:v attached_pic "
                                    "-metadata title=全体 -metadata CUESHEET=x").split(QLatin1Char(' ')) << whole),
                 QString());
        write(at(QStringLiteral("盤/全部.cue")),
              "TITLE \"海\"\nPERFORMER \"誰か\"\nFILE \"全部.wav\" WAVE\nTRACK 01 AUDIO\nTITLE \"朝\"\nINDEX 01 00:00:00\n"
              "TRACK 02 AUDIO\nTITLE \"夜\"\nINDEX 01 00:04:00\n");
        const QByteArray cue = read(at(QStringLiteral("盤/全部.cue")));
        QVERIFY(m_list->load(at(QStringLiteral("盤/全部.cue"))));
        QCOMPARE(m_list->count(), 2);
        m_list->measure();
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->analyzing() && m_list->unmeasured() == 0, 20000);
        QCOMPARE(m_list->entries()[1].duration, 6.0);
        const double gap = m_list->entries()[0].loudness->lufs - m_list->entries()[1].loudness->lufs;
        QVERIFY2(std::abs(gap - 12.04) < 0.5, qPrintable(QString::number(gap)));
        QCOMPARE(m_list->selectDuplicates(), 0); // 同じファイルでも、別の曲

        QVariantMap settings = m_list->encoder()->settings();
        settings.insert(QStringLiteral("directory"), at(QStringLiteral("出力")));
        settings.insert(QStringLiteral("format"), QStringLiteral("flac"));
        settings.insert(QStringLiteral("level"), QStringLiteral("list"));
        settings.insert(QStringLiteral("copyUnchanged"), true);
        m_list->encoder()->start(settings);
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->encoder()->running(), 20000);
        QCOMPARE(m_list->encoder()->finished(), 2);
        const QString out = run(QStringLiteral("ffprobe"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
             QStringLiteral("format=duration:format_tags:stream=codec_type"), at(QStringLiteral("出力/02 夜.flac"))});
        for (const char *wanted : {"duration=6.0", "=夜\n", "=誰か\n", "=海\n", "TAG:track=2\n", "codec_type=video"})
            QVERIFY2(out.contains(QString::fromUtf8(wanted)), qPrintable(out));
        QVERIFY2(!out.contains(QStringLiteral("全体")) && !out.contains(QStringLiteral("CUESHEET"), Qt::CaseInsensitive),
                 qPrintable(out));

        // 並びを変えたら写しができ、CUE シートはそのまま。写しから読んでも同じ範囲
        m_list->select(1);
        m_list->moveSelected(-1);
        m_list->saveNow();
        QCOMPARE(read(at(QStringLiteral("盤/全部.cue"))), cue);
        QVERIFY(m_list->file().endsWith(QStringLiteral("home/全部.m3u8")));
        PlaylistModel again(at(QStringLiteral("home")), m_pool.get(), m_cache.get());
        QVERIFY(again.load(m_list->file()));
        QCOMPARE(again.entries()[0].start, 4.0);
        QCOMPARE(again.entries()[1].end, 4.0);
        QCOMPARE(again.data(again.index(0), PlaylistModel::ArtistRole).toString(), QStringLiteral("誰か"));
        QCOMPARE(again.entries()[0].duration, 6.0);
    }

    // 前の版の「揃えた音量で書き込む」を読み替える
    void readsOldLevels()
    {
        Encoder *encoder = m_list->encoder();
        QSettings().setValue(QStringLiteral("encodePresets"),
                             QVariantMap{{QStringLiteral("入"), QVariantMap{{QStringLiteral("applyGain"), true}}},
                                         {QStringLiteral("切"), QVariantMap{{QStringLiteral("applyGain"), false}}}});
        QCOMPARE(encoder->preset(QStringLiteral("入")).value(QStringLiteral("level")).toString(), QStringLiteral("list"));
        QCOMPARE(encoder->preset(QStringLiteral("切")).value(QStringLiteral("level")).toString(), QStringLiteral("keep"));
        QVERIFY(!encoder->preset(QStringLiteral("切")).contains(QStringLiteral("applyGain")));
        QSettings().remove(QStringLiteral("encodePresets"));
    }

    // 一覧で揃えていなくても、変換の欄だけで大きさを決められる
    void convertsToALevel()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        for (const auto &[name, volume] : {std::pair("大.flac", "-3dB"), std::pair("小.flac", "-20dB")}) {
            QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
                                       {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                                        QStringLiteral("-i"), QStringLiteral("aevalsrc='(0.4+0.6*lt(mod(t,1),0.05))*sin(2764*t)':d=8"),
                                        QStringLiteral("-af"), QStringLiteral("volume=") + QString::fromLatin1(volume), at(QString::fromUtf8(name))}), 0);
            m_list->addPaths({at(QString::fromUtf8(name))});
        }
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->analyzing(), 20000);
        QVERIFY(!m_list->align());
        QVariantMap settings = m_list->encoder()->settings();
        settings.insert(QStringLiteral("directory"), at(QStringLiteral("揃")));
        settings.insert(QStringLiteral("nameTemplate"), QStringLiteral("{name}"));
        settings.insert(QStringLiteral("format"), QStringLiteral("flac"));
        settings.insert(QStringLiteral("level"), QStringLiteral("target"));
        settings.insert(QStringLiteral("levelAt"), -14);
        m_list->encoder()->start(settings); // まだ測っていないので、測るだけ
        QVERIFY(!m_list->encoder()->running());
        QTRY_VERIFY_WITH_TIMEOUT(m_list->unmeasured() == 0, 20000);
        QCOMPARE(m_list->playbackGain(1), 0.0); // 再生の音量は変わらない
        m_list->encoder()->start(settings);
        QTRY_COMPARE_WITH_TIMEOUT(m_list->encoder()->finished(), 2, 20000);
        for (const char *name : {"大.flac", "小.flac"}) {
            QProcess ffmpeg;
            ffmpeg.start(QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(at(QStringLiteral("揃/") + QString::fromUtf8(name))));
            QVERIFY(ffmpeg.waitForFinished());
            const auto got = MediaInfo::parseLoudness(ffmpeg.readAllStandardError());
            QVERIFY(got);
            QVERIFY2(std::abs(got->lufs + 14) < 1.0 && got->truePeak < -0.5,
                     qPrintable(QStringLiteral("%1 %2").arg(got->lufs).arg(got->truePeak)));
        }
    }

    void stopLeavesNothingBehind()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg がありません");
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"),
                                   {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-f"),
                                    QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=1200"),
                                    at(QStringLiteral("長い.flac"))}),
                 0);
        m_list->addPaths({at(QStringLiteral("長い.flac"))});
        QTRY_VERIFY_WITH_TIMEOUT(!m_list->analyzing(), 20000);
        QVariantMap settings = m_list->encoder()->settings();
        settings.insert(QStringLiteral("directory"), at(QStringLiteral("出力")));
        settings.insert(QStringLiteral("format"), QStringLiteral("opus"));
        settings.insert(QStringLiteral("level"), QStringLiteral("keep"));
        m_list->encoder()->start(settings);
        QCOMPARE(m_list->encoder()->waiting(), 1);
        QTest::qWait(150);
        m_list->encoder()->stop();
        QCOMPARE(m_list->encoder()->waiting(), 0);
        QVERIFY(!m_list->encoder()->running());
        QVERIFY(QDir(at(QStringLiteral("出力"))).isEmpty());
        QCOMPARE(m_list->encoder()->remaining(), 1);
        m_list->encoder()->resume();
        QTRY_COMPARE_WITH_TIMEOUT(m_list->encoder()->finished(), 1, 60000);
    }
};

QTEST_GUILESS_MAIN(PlaylistTest)
#include "tst_Playlist.moc"
