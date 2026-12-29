#include "Rhythm.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

QByteArray tone(double frequency, double seconds, double loud = 0.5)
{
    QByteArray samples;
    for (int i = 0; i < int(seconds * Spectrum::kRate); ++i) {
        const qint16 value = qToLittleEndian(qint16(loud * 32767 * std::sin(2 * std::numbers::pi * frequency * i / Spectrum::kRate)));
        samples.append(reinterpret_cast<const char *>(&value), 2);
    }
    return samples;
}

// 静かな前奏（0〜10 秒）、太鼓がまばらな所（〜20）、太鼓が細かく鳴る大きな所（〜30）、静かな後奏（〜40）
QByteArray sections()
{
    const int count = Spectrum::kRate * 40;
    QByteArray sound(count * 2, 0);
    auto *samples = reinterpret_cast<qint16 *>(sound.data());
    quint32 seed = 7;
    for (int i = 0; i < count; ++i) {
        const double t = double(i) / Spectrum::kRate;
        seed = seed * 1664525u + 1013904223u;
        const double noise = double(seed >> 8) / double(1 << 24) * 2 - 1;
        double v = 0.06 * (std::sin(2 * M_PI * 220 * t) + std::sin(2 * M_PI * 277 * t) + std::sin(2 * M_PI * 330 * t));
        const auto hit = [&](double every, double offset) { return std::fmod(t - offset + 100 * every, every); };
        if (t >= 10 && t < 20)
            v += 0.5 * std::exp(-hit(1.0, 0) * 20) * std::sin(2 * M_PI * 70 * hit(1.0, 0));
        if (t >= 20 && t < 30) {
            v *= 2;
            v += 0.6 * std::exp(-hit(0.25, 0) * 22) * std::sin(2 * M_PI * 70 * hit(0.25, 0));
            v += 0.35 * std::exp(-hit(0.5, 0.25) * 18) * noise;
            v += 0.12 * std::exp(-hit(0.125, 0) * 60) * noise;
        }
        samples[i] = qToLittleEndian(qint16(std::clamp(v, -1.0, 1.0) * 26000));
    }
    return sound;
}

QByteArray wavFile(const QByteArray &sound)
{
    QByteArray head("RIFF");
    const auto number = [&](auto value) {
        value = qToLittleEndian(value);
        head.append(reinterpret_cast<const char *>(&value), sizeof value);
    };
    number(quint32(36 + sound.size()));
    head += "WAVEfmt ";
    number(quint32(16)); number(quint16(1)); number(quint16(1));
    number(quint32(Spectrum::kRate)); number(quint32(Spectrum::kRate * 2)); number(quint16(2)); number(quint16(16));
    head += "data";
    number(quint32(sound.size()));
    return head + sound;
}

qsizetype loudest(const Spectrum::Levels &levels)
{
    return std::max_element(levels.cbegin(), levels.cend()) - levels.cbegin();
}

} // namespace

class RhythmTest : public QObject
{
    Q_OBJECT

private slots:
    void bandsFollowTheSound()
    {
        Spectrum spectrum;
        const QByteArray song = tone(80, 1) + QByteArray(Spectrum::kRate * 2, '\0') + tone(3000, 1);
        for (qsizetype i = 0; i < song.size(); i += 1000) // 少しずつ渡しても同じ
            spectrum.feed(song.mid(i, 1000));
        QVERIFY(std::abs(spectrum.length() - 3) < 0.05);
        QVERIFY(loudest(spectrum.at(0.5)) <= 2);
        QVERIFY(spectrum.at(0.5)[size_t(loudest(spectrum.at(0.5)))] > 0.7f);
        QCOMPARE(spectrum.at(1.5), Spectrum::Levels{});
        QVERIFY(loudest(spectrum.at(2.5)) >= 11);
        QCOMPARE(spectrum.at(9), Spectrum::Levels{});

        QVERIFY(std::max({spectrum.rise(2.0), spectrum.rise(2.02), spectrum.rise(2.04)}) > 0.025f); // 音が出た所
        QVERIFY(spectrum.rise(0.5) < 0.01f && spectrum.rise(1.5) < 0.01f);
        const Spectrum::Wave wave = spectrum.wave(0.5);
        QVERIFY(std::abs(*std::max_element(wave.cbegin(), wave.cend()) - 0.5f) < 0.03f);
        QVERIFY(std::abs(wave[0]) < 0.05f && wave[8] > 0.2f); // 0 から上がる所で始まる
        QCOMPARE(spectrum.wave(1.5), Spectrum::Wave{});
    }

    void findsTheTempo()
    {
        for (const double bpm : {75.0, 100.0, 128.0, 170.0}) {
            QByteArray sound(Spectrum::kRate * 12 * 2, 0);
            auto *samples = reinterpret_cast<qint16 *>(sound.data());
            for (int i = 0; i < Spectrum::kRate * 12; ++i) {
                const double t = double(i) / Spectrum::kRate, beat = std::fmod(t, 60 / bpm);
                samples[i] = qint16(14000 * std::exp(-beat * 25) * std::sin(2 * M_PI * 90 * beat) + 1500 * std::sin(2 * M_PI * 330 * t));
            }
            Spectrum spectrum;
            spectrum.feed(sound);
            const double found = spectrum.tempo(6);
            QVERIFY2(std::abs(found - bpm) < bpm * 0.03, qPrintable(QStringLiteral("%1 -> %2").arg(bpm).arg(found)));
        }
        Spectrum quiet;
        quiet.feed(QByteArray(Spectrum::kRate * 12 * 2, 0));
        QCOMPARE(quiet.tempo(6), 0.0);
    }

    // 盛り上がりは、同じ曲の中で比べる。静かな所が続いても、静かなまま
    void livelinessFollowsTheSection()
    {
        Spectrum spectrum;
        spectrum.feed(sections());
        const auto at = [&](double from, double to) {
            float sum = 0;
            int n = 0;
            for (double t = from; t < to; t += 0.25, ++n)
                sum += spectrum.lively(t);
            return sum / float(n);
        };
        const float intro = at(2, 8), verse = at(12, 18), chorus = at(22, 28), outro = at(32, 39);
        qInfo() << "盛り上がり" << intro << verse << chorus << outro << spectrum.lively(21) << spectrum.lively(31.5);
        QVERIFY2(intro < 0.15f && outro < 0.15f, qPrintable(QStringLiteral("%1 %2").arg(intro).arg(outro)));
        QVERIFY2(chorus > 0.85f, qPrintable(QString::number(chorus)));
        QVERIFY2(verse > intro + 0.1f && verse < chorus - 0.2f, qPrintable(QString::number(verse)));
        // 場面の真ん中では、その場面の値になる
        QVERIFY(spectrum.lively(22.5) > 0.8f && spectrum.lively(17.5) < 0.3f);
        QVERIFY(spectrum.lively(32.5) < 0.2f && spectrum.lively(27.5) > 0.8f);
        // 太鼓を打った所で跳ねる
        QVERIFY(spectrum.kick(22.0) > 0.5f || spectrum.kick(22.02) > 0.5f || spectrum.kick(22.04) > 0.5f);
        QVERIFY(spectrum.kick(5) < 0.2f);
        Spectrum quiet;
        quiet.feed(QByteArray(Spectrum::kRate * 4 * 2, 0));
        QCOMPARE(quiet.lively(2), 0.f);
    }

    // 星の中を進む速さは、にぎやかな所で速く、静かな所で遅い
    void starsSpeedFollowsTheSection()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("場面.wav")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wavFile(sections()));
        file.close();
        Rhythm rhythm;
        QSignalSpy read(&rhythm, &Rhythm::read);
        rhythm.open(file.fileName());
        if (!read.wait(8000))
            QSKIP("ffmpeg が無い");
        const auto travel = [&](double from, double to) {
            for (double t = from - 5; t < from; t += 1.0 / 60)
                rhythm.advance(1.0 / 60, t, true); // 速さを落ち着かせる
            const double start = rhythm.ride();
            for (double t = from; t < to; t += 1.0 / 60)
                rhythm.advance(1.0 / 60, t, true);
            return (rhythm.ride() - start) / (to - from);
        };
        const double intro = travel(5, 8.5), verse = travel(15, 18.5), chorus = travel(25, 28), outro = travel(35, 39);
        const QString told = QStringLiteral("%1 %2 %3 %4").arg(intro).arg(verse).arg(chorus).arg(outro);
        qInfo() << "進む速さ" << told;
        QVERIFY2(chorus > intro * 5 && chorus > outro * 5 && chorus < intro * 11, qPrintable(told));
        QVERIFY2(verse > intro * 1.05 && chorus > verse * 1.5, qPrintable(told));
        QVERIFY2(intro > 0.4, qPrintable(told)); // 静かでも止まらない

        // 酔わないように: 速さの変わり方はゆるやかで、太鼓を打つたびに揺れない
        rhythm.advance(1.0 / 60, 15, true);
        double steepest = 0, before = rhythm.pace();
        double low = 1e9, high = 0;
        for (double t = 15; t < 35; t += 1.0 / 60) {
            rhythm.advance(1.0 / 60, t, true);
            steepest = std::max(steepest, std::abs(rhythm.pace() - before) * 60);
            before = rhythm.pace();
            if (t > 23.5 && t < 26.5) { // サビの真ん中
                low = std::min(low, rhythm.pace());
                high = std::max(high, rhythm.pace());
            }
        }
        qInfo() << "一番急な変わり方（1 秒あたり）" << steepest << "サビの中の揺れ" << high - low;
        QVERIFY2(steepest <= 0.46, qPrintable(QString::number(steepest)));
        QVERIFY2(high - low < 0.1, qPrintable(QString::number(high - low)));
    }

    void readsASongAndFollowsThePosition()
    {
        QTemporaryDir dir;
        // 1 秒の無音の後に、1 秒の低い音
        const QByteArray sound = QByteArray(Spectrum::kRate * 2, '\0') + tone(80, 1);
        QByteArray head("RIFF");
        const auto number = [&](auto value) {
            value = qToLittleEndian(value);
            head.append(reinterpret_cast<const char *>(&value), sizeof value);
        };
        number(quint32(36 + sound.size()));
        head += "WAVEfmt ";
        number(quint32(16)); number(quint16(1)); number(quint16(1));
        number(quint32(Spectrum::kRate)); number(quint32(Spectrum::kRate * 2)); number(quint16(2)); number(quint16(16));
        head += "data";
        number(quint32(sound.size()));
        QFile file(dir.filePath(QStringLiteral("曲.wav")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(head + sound);
        file.close();

        Rhythm rhythm;
        QSignalSpy read(&rhythm, &Rhythm::read);
        rhythm.open(file.fileName());
        if (!read.wait(8000))
            QSKIP("ffmpeg が無い");
        QVERIFY(std::abs(rhythm.known() - 2) < 0.05);
        const auto run = [&](double from, bool playing) {
            for (int i = 0; i < 30; ++i)
                rhythm.advance(1.0 / 60, from + (playing ? i / 60.0 : 0), playing);
        };
        run(0.2, true);
        QVERIFY(rhythm.pulse().x() < 0.05f);
        run(1.2, true); // 飛んでも、すぐ付いてくる
        QVERIFY(rhythm.pulse().x() > 0.2f);
        QVERIFY(!rhythm.still());
        const double flow = rhythm.flow();
        QVERIFY2(rhythm.haze()(0, 1) > 0.1f, qPrintable(QString::number(rhythm.haze()(0, 1))));
        // ブラースコープは、続けて見ても疲れないように、1 コマで大きく動かない
        const float before = rhythm.wave1()(0, 0);
        rhythm.advance(1.0 / 60, 1.7, true);
        QVERIFY(std::abs(rhythm.wave1()(0, 0) - before) < 0.12f);
        QVERIFY(rhythm.crest()(0, 0) > 0.2f);
        for (int i = 0; i < 12; ++i)
            run(1.7, false);
        QVERIFY(rhythm.still()); // 止めると、おさまる
        QVERIFY(rhythm.flow() > flow);

        // 花火は、音の出だし（1 秒の所）でちょうど開くように、先に上がる
        Rhythm sky;
        sky.open(file.fileName());
        QSignalSpy ready(&sky, &Rhythm::read);
        QVERIFY(ready.wait(8000));
        double opened = -1;
        for (int i = 0; i < 75 && opened < 0; ++i) {
            sky.advance(1.0 / 60, i / 60.0, true);
            if (sky.shots()(0, 0) >= Rhythm::kClimb)
                opened = i / 60.0;
        }
        QVERIFY2(std::abs(opened - 1) < 0.08, qPrintable(QString::number(opened)));

        rhythm.open(file.fileName(), 1, 1.5); // ファイルの一部だけ
        QVERIFY(read.wait(8000));
        QVERIFY(std::abs(rhythm.known() - 0.5) < 0.05);
        run(0.1, true);
        QVERIFY(rhythm.pulse().x() > 0.2f);

        rhythm.open(QStringLiteral("https://a.example/b.mp3")); // 中身が分からなくても、ゆるやかに動く
        run(0, true);
        QVERIFY(rhythm.pulse().x() > 0.05f);
    }
};

QTEST_GUILESS_MAIN(RhythmTest)
#include "tst_Rhythm.moc"
