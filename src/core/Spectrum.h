#pragma once

#include <QByteArray>
#include <QList>

#include <array>

// 曲の音を、短い時間ごとの「高さ別の強さ」に変える。エフェクトの動きの元。
// 音は 1 つの声（モノラル）の 16 ビットで、少しずつ渡してよい
class Spectrum
{
public:
    static constexpr int kBands = 16;
    static constexpr int kRate = 22050;        // 受け取る音の細かさ（Hz）
    static constexpr int kStep = kRate / 50;   // 0.02 秒ごと
    static constexpr double kStepSeconds = double(kStep) / kRate;
    using Levels = std::array<float, kBands>;  // 低い音から順に、0（無音）〜1

    void clear();
    void feed(const QByteArray &samples);
    double length() const { return m_frames.size() / kBands * kStepSeconds; } // 調べ終えた所（秒）
    // その時の強さ。間は前後からならす。まだ調べていない所は、全部 0
    Levels at(double seconds) const;
    // その時の、音の立ち上がりの強さ。打楽器や、音の出だしで大きくなる
    float rise(double seconds) const;

    // そのあたり（前後 6 秒）の、曲の速さ（BPM）。はっきりした拍が無ければ 0
    double tempo(double seconds) const;

    static constexpr int kPoints = 64;
    using Wave = std::array<float, kPoints>;
    // その時から約 0.012 秒ぶんの波の形。-1〜1。形が落ち着いて見えるように、上向きに 0 をよぎる所から始める
    // like を渡すと、近くの中から、それに一番似た所を選ぶ（続けて見ても、形が飛び跳ねない）
    Wave wave(double seconds, const Wave &like = {}) const;

private:
    static constexpr int kWindow = 1024;
    void measure();

    QByteArray m_rest;       // まだ使っていない音
    static constexpr int kThin = 4;
    QByteArray m_wave;       // 波の形。4 つごとの平均を 1 バイトで
    int m_sum = 0, m_summed = 0;
    QByteArray m_frames;     // kBands 個ずつ。1 つ 1 バイト
};
