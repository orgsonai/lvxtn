#include "MediaInfo.h"
#include "MediaKind.h"
#include "Midi.h"
#include "MidiRenderer.h"
#include "TaskPool.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QTest>

namespace {

// MIDI のファイルを組み立てる
QByteArray number(quint32 value, int size)
{
    QByteArray bytes;
    for (int i = size - 1; i >= 0; --i)
        bytes += char((value >> (8 * i)) & 0xff);
    return bytes;
}

QByteArray delta(quint32 ticks)
{
    QByteArray bytes(1, char(ticks & 0x7f));
    while (ticks >>= 7)
        bytes.prepend(char(0x80 | (ticks & 0x7f)));
    return bytes;
}

QByteArray meta(quint32 ticks, int type, const QByteArray &data)
{
    return delta(ticks) + char(0xff) + char(type) + delta(quint32(data.size())) + data;
}

QByteArray track(const QByteArray &events)
{
    const QByteArray all = events + meta(0, 0x2f, {});
    return "MTrk" + number(quint32(all.size()), 4) + all;
}

// 480 刻みで 1 拍。最初は 120 BPM（1 拍 0.5 秒）、2 拍目から 60 BPM（1 拍 1 秒）
QByteArray song(const QByteArray &words, bool runningStatus = true)
{
    const QByteArray first = meta(0, 0x03, QStringLiteral("テストの曲").toUtf8()) + meta(0, 0x51, number(500000, 3))
        + meta(960, 0x51, number(1000000, 3));
    // 音を出して止める。2 つ目以降は同じ種類の印を省く書き方（running status）でも読める
    QByteArray notes = delta(0) + char(0x90) + char(60) + char(100);
    notes += runningStatus ? delta(480) + char(60) + char(0) : delta(480) + char(0x80) + char(60) + char(0);
    notes += delta(0) + char(0xf0) + delta(3) + QByteArray("\x7e\x7f\xf7", 3); // 途中の SysEx も読み飛ばす
    notes += delta(960) + char(0x90) + char(64) + char(90) + delta(0) + char(0x80) + char(64) + char(0); // 3 拍目の終わり = 2 秒
    return "MThd" + number(6, 4) + number(1, 2) + number(3, 2) + number(480, 2) + track(first) + track(notes) + track(words);
}

// 確かめるための小さな音色。正弦波 1 つを、どの音の高さにも使う
QByteArray sineFont()
{
    const auto le = [](quint32 value, int size) {
        QByteArray bytes;
        for (int i = 0; i < size; ++i)
            bytes += char((value >> (8 * i)) & 0xff);
        return bytes;
    };
    const auto chunk = [&](const QByteArray &id, const QByteArray &data) { return id + le(quint32(data.size()), 4) + data; };
    const auto name = [](const char *text) { QByteArray bytes(text); bytes.resize(20, '\0'); return bytes; };
    const int count = 4410;
    QByteArray samples;
    for (int i = 0; i < count; ++i)
        samples += le(quint32(quint16(qint16(12000 * std::sin(2 * M_PI * i / 100)))), 2);
    samples += QByteArray(92, '\0');
    const QByteArray info = chunk("LIST", "INFO" + chunk("ifil", le(2, 2) + le(1, 2)) + chunk("isng", QByteArray("EMU8000", 8)));
    const QByteArray sdta = chunk("LIST", "sdta" + chunk("smpl", samples));
    const QByteArray pdta = chunk("LIST", "pdta"
        + chunk("phdr", name("Sine") + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(0, 4) + le(0, 4)
                            + name("EOP") + le(0, 2) + le(0, 2) + le(1, 2) + le(0, 4) + le(0, 4) + le(0, 4))
        + chunk("pbag", le(0, 2) + le(0, 2) + le(1, 2) + le(0, 2)) + chunk("pmod", QByteArray(10, '\0'))
        + chunk("pgen", le(41, 2) + le(0, 2) + le(0, 2) + le(0, 2))
        + chunk("inst", name("Sine") + le(0, 2) + name("EOI") + le(1, 2))
        + chunk("ibag", le(0, 2) + le(0, 2) + le(2, 2) + le(0, 2)) + chunk("imod", QByteArray(10, '\0'))
        + chunk("igen", le(54, 2) + le(1, 2) + le(53, 2) + le(0, 2) + le(0, 2) + le(0, 2))
        + chunk("shdr", name("Sine") + le(0, 4) + le(count, 4) + le(100, 4) + le(4400, 4) + le(44100, 4) + char(69) + char(0) + le(0, 2) + le(1, 2)
                            + name("EOS") + QByteArray(26, '\0')));
    return chunk("RIFF", "sfbk" + info + sdta + pdta);
}

QByteArray lyric(quint32 ticks, const QByteArray &text, int type = 0x05)
{
    return meta(ticks, type, text);
}

} // namespace

class MidiTest : public QObject
{
    Q_OBJECT

private slots:
    void kinds()
    {
        for (const char *name : {"a.mid", "a.MIDI", "a.kar", "a.rmi"}) {
            QVERIFY(Midi::isMidi(QString::fromLatin1(name)));
            QCOMPARE(Media::kindOfName(QString::fromLatin1(name)), MediaKind::Audio);
        }
        QVERIFY(!Midi::isMidi(QStringLiteral("a.mp3")));
    }

    void readsLengthTitleAndLyrics()
    {
        // 行の頭の「/」と「\」は改行。「@」で始まるものは見出し
        const QByteArray words = lyric(0, "@TKaraoke", 0x01) + lyric(0, "Hel", 0x01) + lyric(240, "lo", 0x01)
            + lyric(240, "/wor", 0x01) + lyric(480, "ld", 0x01) + lyric(480, "!", 0x01);
        const auto read = Midi::read(song(words));
        QVERIFY(read);
        QVERIFY2(std::abs(read->seconds - 2.0) < 0.01, qPrintable(QString::number(read->seconds)));
        QCOMPARE(read->title, QStringLiteral("テストの曲"));
        QCOMPARE(read->lyrics.lines.size(), 2);
        QCOMPARE(read->lyrics.lines[0].text(), QStringLiteral("Hello"));
        QCOMPARE(read->lyrics.lines[0].start, 0);
        QCOMPARE(read->lyrics.lines[0].parts[1].start, 250); // 240 刻み = 0.25 秒
        QCOMPARE(read->lyrics.lines[1].text(), QStringLiteral("world!"));
        QCOMPARE(read->lyrics.lines[1].start, 500);
        QCOMPARE(read->lyrics.lines[1].parts[1].start, 1000); // テンポが変わる所
        QCOMPARE(read->lyrics.lines[1].parts[2].start, 2000); // 変わった後は 1 拍 1 秒

        // 音を止める印を省かない書き方でも同じ
        QVERIFY(std::abs(Midi::read(song(words, false))->seconds - 2.0) < 0.01);
    }

    void lyricEventsWinAndJapaneseIsDecoded()
    {
        QStringEncoder sjis("Shift_JIS");
        if (!sjis.isValid())
            QSKIP("この Qt は Shift_JIS を知らない");
        // 歌詞の印（0x05）があれば、そちらを使う。文字コードは Shift_JIS
        const QByteArray words = lyric(0, "ignored", 0x01) + lyric(0, sjis(QStringLiteral("あさ"))) + lyric(480, sjis(QStringLiteral("ひ\r")))
            + lyric(480, sjis(QStringLiteral("よる")));
        const auto read = Midi::read(song(words));
        QVERIFY(read);
        QCOMPARE(read->lyrics.lines.size(), 2);
        QCOMPARE(read->lyrics.lines[0].text(), QStringLiteral("あさひ"));
        QCOMPARE(read->lyrics.lines[1].text(), QStringLiteral("よる"));
    }

    void riffWrappedAndBroken()
    {
        const QByteArray plain = song({});
        const auto little = [](qsizetype value) {
            QByteArray bytes;
            for (int i = 0; i < 4; ++i)
                bytes += char((value >> (8 * i)) & 0xff);
            return bytes;
        };
        const QByteArray riff = "RIFF" + little(plain.size() + 12) + "RMIDdata" + little(plain.size()) + plain;
        QVERIFY(Midi::read(riff));
        QVERIFY(!Midi::read("not a midi file"));
        QVERIFY(!Midi::read(plain.left(30))); // 途中で切れている
    }

    // ffprobe の代わりに、同じ形の答えを作る。曲名・長さ・歌詞が MediaInfo でそのまま読める
    void answersLikeFfprobe()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("曲.kar")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(song(lyric(0, "@KMIDI KARAOKE FILE", 0x01) + lyric(0, "Hi", 0x01) + lyric(480, " there", 0x01)));
        file.close();
        const QByteArray json = Midi::probe(file.fileName());
        const auto info = MediaInfo::parseProbe(json);
        QVERIFY(info);
        QVERIFY(info->hasAudio && !info->hasVideo);
        QCOMPARE(info->title, QStringLiteral("テストの曲"));
        QVERIFY(std::abs(info->duration - 2.0 - Midi::kTail) < 0.05); // 音にした時と同じ長さ
        QVERIFY(MediaInfo::parseLyrics(json).contains(QStringLiteral("there")));
        QVERIFY(Midi::probe(dir.filePath(QStringLiteral("無い.mid"))).isEmpty());
    }

    void findsTheMidiInArguments()
    {
        const QStringList args{QStringLiteral("-i"), QStringLiteral("file:/x/曲.mid"), QStringLiteral("-f"), QStringLiteral("null")};
        QCOMPARE(Midi::argument(args), 1);
        QCOMPARE(Midi::swap(args, 1, QStringLiteral("/c/a.flac"))[1], QStringLiteral("file:/c/a.flac"));
        QCOMPARE(Midi::swap({QStringLiteral("/x/曲.mid")}, 0, QStringLiteral("/c/a.flac"))[0], QStringLiteral("/c/a.flac"));
        QCOMPARE(Midi::argument({QStringLiteral("-i"), QStringLiteral("file:/x/a.flac")}), -1);
    }

    void soundFonts()
    {
        QTemporaryDir dir;
        const QString fonts = dir.filePath(QStringLiteral("soundfonts"));
        QDir().mkpath(fonts);
        for (const char *name : {"Zeta.sf3", "FluidR3_GM.sf2", "notes.txt"}) {
            QFile file(fonts + QLatin1Char('/') + QString::fromLatin1(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }
        const QStringList found = Midi::fontFiles({fonts, dir.filePath(QStringLiteral("無い"))});
        QCOMPARE(found.size(), 2);
        QCOMPARE(Midi::pickFont(QStringLiteral("auto"), found), fonts + QStringLiteral("/FluidR3_GM.sf2"));
        QCOMPARE(Midi::pickFont(fonts + QStringLiteral("/Zeta.sf3"), found), fonts + QStringLiteral("/Zeta.sf3"));
        QCOMPARE(Midi::pickFont(QStringLiteral("/消えた.sf2"), found), fonts + QStringLiteral("/FluidR3_GM.sf2")); // 無くなったら、おまかせ
        QCOMPARE(Midi::pickFont(QStringLiteral("auto"), {}), QString());
    }

    // 変換などが MIDI を頼むと、音にしてから動く。ffprobe の代わりの答えは、音にせずにすぐ返す
    void toolsGetTheSound()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("fluidsynth")).isEmpty() || QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("fluidsynth か ffmpeg が無い");
        QTemporaryDir dir;
        qputenv("XDG_CACHE_HOME", QFile::encodeName(dir.filePath(QStringLiteral("cache")))); // 本物の一時置き場を使わない
        QFile font(dir.filePath(QStringLiteral("Sine.sf2")));
        QVERIFY(font.open(QIODevice::WriteOnly));
        font.write(sineFont());
        font.close();
        const QString midi = dir.filePath(QStringLiteral("曲.mid"));
        QFile file(midi);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(song({}));
        file.close();
        Midi::setFont(font.fileName());

        TaskPool pool;
        QObject owner;
        std::optional<TaskPool::Result> probed, decoded;
        pool.add(&owner, QStringLiteral("ffprobe"), MediaInfo::probeArguments(midi), [&](const TaskPool::Result &r) { probed = r; });
        QTRY_VERIFY(probed);
        QVERIFY(probed->ok);
        QVERIFY(!QFileInfo::exists(Midi::rendered(midi))); // 長さを知るだけでは、音にしない
        QCOMPARE(MediaInfo::parseProbe(probed->output)->title, QStringLiteral("テストの曲"));

        pool.add(&owner, QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(midi), [&](const TaskPool::Result &r) { decoded = r; });
        QTRY_VERIFY_WITH_TIMEOUT(decoded, 20000);
        QVERIFY2(decoded->ok, decoded->log.constData());
        QVERIFY(MediaInfo::parseLoudness(decoded->log)); // 音がある
        QVERIFY(QFileInfo::exists(Midi::rendered(midi)));
        QCOMPARE(Midi::source(midi), Midi::rendered(midi));

        // 音色が無ければ、理由を付けて失敗する
        Midi::setFont({});
        const QString other = dir.filePath(QStringLiteral("別.mid"));
        QVERIFY(QFile::copy(midi, other));
        std::optional<TaskPool::Result> failed;
        pool.add(&owner, QStringLiteral("ffmpeg"), MediaInfo::loudnessArguments(other), [&](const TaskPool::Result &r) { failed = r; });
        QTRY_VERIFY(failed);
        QVERIFY(!failed->ok && failed->log.contains("SoundFont"));
        qunsetenv("XDG_CACHE_HOME");
    }

    // 作った音は、ファイルと音色ごとに 1 つ。どちらかが変われば別のもの
    void renderedNames()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.mid"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(song({}));
        file.close();
        const QString one = Midi::renderedFor(path, QStringLiteral("/f/a.sf2"));
        QVERIFY(one.endsWith(QLatin1String(".flac")));
        QCOMPARE(Midi::renderedFor(path, QStringLiteral("/f/a.sf2")), one);
        QVERIFY(Midi::renderedFor(path, QStringLiteral("/f/b.sf2")) != one);
        QCOMPARE(Midi::original(one), path);
        QCOMPARE(Midi::renderedFor(path, {}), QString()); // 音色が無ければ作れない
    }
};

QTEST_GUILESS_MAIN(MidiTest)
#include "tst_Midi.moc"
