#pragma once

#include "Spectrum.h"

#include <QMatrix4x4>
#include <QObject>
#include <QVector4D>

class QProcess;

// エフェクトを動かす値。曲を先に読んで音の強さに変えておき、再生位置で引く。
// 再生の側には何も挟まないので、鳴り方は変わらない。飛ばしても、ずれない
class Rhythm : public QObject
{
    Q_OBJECT
    // 低い音から高い音までの 16 段。4 つずつ
    Q_PROPERTY(QVector4D low READ low NOTIFY moved)
    Q_PROPERTY(QVector4D mid READ mid NOTIFY moved)
    Q_PROPERTY(QVector4D high READ high NOTIFY moved)
    Q_PROPERTY(QVector4D top READ top NOTIFY moved)
    Q_PROPERTY(QVector4D pulse READ pulse NOTIFY moved) // 低い音・真ん中・高い音・拍（打った時に 1 へ跳ね、すぐ下がる）
    Q_PROPERTY(QMatrix4x4 crest READ crest NOTIFY moved) // 16 段それぞれの、最近の頂点。少し残ってから下がる
    // 今の波の形。64 点を、前から 16 点ずつ
    Q_PROPERTY(QMatrix4x4 wave0 READ wave0 NOTIFY moved)
    Q_PROPERTY(QMatrix4x4 wave1 READ wave1 NOTIFY moved)
    Q_PROPERTY(QMatrix4x4 wave2 READ wave2 NOTIFY moved)
    Q_PROPERTY(QMatrix4x4 wave3 READ wave3 NOTIFY moved)
    Q_PROPERTY(QMatrix4x4 haze READ haze NOTIFY moved) // 波の大きさの名残。横に 16 段
    // 花火の 8 発。列 0・1 が打ち上げてからの秒（無ければ負）、列 2・3 が種類を決める数。
    // 曲を先に読んであるので、上がる時間だけ早く打ち、音の出だしちょうどで開く
    Q_PROPERTY(QMatrix4x4 shots READ shots NOTIFY moved)
    Q_PROPERTY(double flow READ flow NOTIFY moved)      // 音が大きいほど速く進む時の流れ。曲が替わっても戻らない
    Q_PROPERTY(double ride READ ride NOTIFY moved)      // 曲の速さ（BPM）で進む時の流れ
    Q_PROPERTY(double pace READ pace NOTIFY moved)      // 今の速さ。その曲の静かな所で 0.3、にぎやかな所で 2 くらい。ゆっくり変わる。止まれば 0
    Q_PROPERTY(bool still READ still NOTIFY stillChanged) // 止まっていて、もう動くものが無い

public:
    explicit Rhythm(QObject *parent = nullptr);
    ~Rhythm() override;

    // この曲を調べる。start と end は、ファイルの一部だけの時の範囲（秒）。空ならやめる
    Q_INVOKABLE void open(const QString &path, double start = 0, double end = 0);
    // 画面を 1 回描くごとに呼ぶ。position は曲の頭からの秒
    Q_INVOKABLE void advance(double seconds, double position, bool playing);

    QVector4D low() const { return part(0); }
    QVector4D mid() const { return part(4); }
    QVector4D high() const { return part(8); }
    QVector4D top() const { return part(12); }
    QVector4D pulse() const { return m_pulse; }
    QMatrix4x4 crest() const { return pack(m_crest.data()); }
    QMatrix4x4 wave0() const { return pack(m_wave.data()); }
    QMatrix4x4 wave1() const { return pack(m_wave.data() + 16); }
    QMatrix4x4 wave2() const { return pack(m_wave.data() + 32); }
    QMatrix4x4 wave3() const { return pack(m_wave.data() + 48); }
    QMatrix4x4 haze() const { return pack(m_haze.data()); }
    QMatrix4x4 shots() const { return pack(m_shots.data()); }
    static constexpr double kClimb = 0.7; // 花火が上がって、開くまで（秒）
    double flow() const { return m_flow; }
    double ride() const { return m_ride; }
    double pace() const { return m_pace; }
    bool still() const { return m_still; }
    double known() const { return m_spectrum.length(); } // 調べ終えた所（秒）

signals:
    void moved();
    void stillChanged();
    void read();

private:
    QVector4D part(int from) const;
    static QMatrix4x4 pack(const float *values); // 列ごとに 4 つずつ
    void launch(double seconds, bool playing);
    void take();
    void stop();

    Spectrum m_spectrum;
    QString m_song;
    QString m_waitMidi; // 音にし終わるのを待っている MIDI
    std::pair<double, double> m_waitRange;
    QProcess *m_process = nullptr;
    Spectrum::Levels m_levels{};
    QVector4D m_pulse;
    double m_clock = 0;    // 今の位置。再生の側から来る値は飛び飛びなので、間を自分で進める
    double m_told = -1;    // 前に来た位置
    float m_peak = 0.5f;   // 最近の一番大きい音。小さい曲でも動くように、これで割る
    float m_calm = 0;      // 低い音の、ならした強さ。これより急に強くなった所を拍とみなす
    double m_flow = 0;
    double m_ride = 0, m_pace = 0;
    double m_tempo = 0;    // 今のあたりの BPM。分からなければ 0
    double m_sinceTempo = 1;
    double m_idle = 0;     // 中身が分からない間の、ゆるやかな動き
    bool m_still = true;
    std::array<float, 16> m_crest{}, m_crestAge{}, m_haze{};
    Spectrum::Wave m_wave{};
    std::array<float, 16> m_shots; // 前の 8 つが秒、後の 8 つが種類。整数の部分は勢い（0〜9）
    float m_waveTop = 0.08f; // 最近の一番大きい波。小さい曲でも見えるように、これで割る
    float m_riseCalm = 0;  // 音の立ち上がりの、ならした強さ
    double m_sinceShot = 0;
};
