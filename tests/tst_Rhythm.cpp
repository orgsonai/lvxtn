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
        for (int i = 0; i < 10; ++i)
            run(1.7, false);
        QVERIFY(rhythm.still()); // 止めると、おさまる
        QVERIFY(rhythm.flow() > flow);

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
