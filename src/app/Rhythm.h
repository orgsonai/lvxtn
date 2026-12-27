#pragma once

#include "Spectrum.h"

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
    Q_PROPERTY(double flow READ flow NOTIFY moved)      // 音が大きいほど速く進む時の流れ。曲が替わっても戻らない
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
    double flow() const { return m_flow; }
    bool still() const { return m_still; }
    double known() const { return m_spectrum.length(); } // 調べ終えた所（秒）

signals:
    void moved();
    void stillChanged();
    void read();

private:
    QVector4D part(int from) const;
    void take();
    void stop();

    Spectrum m_spectrum;
    QString m_song;
    QProcess *m_process = nullptr;
    Spectrum::Levels m_levels{};
    QVector4D m_pulse;
    double m_clock = 0;    // 今の位置。再生の側から来る値は飛び飛びなので、間を自分で進める
    double m_told = -1;    // 前に来た位置
    float m_peak = 0.5f;   // 最近の一番大きい音。小さい曲でも動くように、これで割る
    float m_calm = 0;      // 低い音の、ならした強さ。これより急に強くなった所を拍とみなす
    double m_flow = 0;
    double m_idle = 0;     // 中身が分からない間の、ゆるやかな動き
    bool m_still = true;
};
