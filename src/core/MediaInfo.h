#pragma once

#include "Loudness.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>

// ffprobe・ffmpeg へ渡す命令と、返ってきた文字の読み取り。
// 動かすのは TaskPool。ここは文字だけを扱う
struct MediaInfo {
    QString title;
    QString artist;
    QString album;
    QString albumArtist; // 何人もの曲が入ったアルバムの、代表の名前。TrackCache には残さない
    QString disc;
    QString track; // "3/9" のような形のこともある
    QString codec;
    double duration = 0;
    int bitrate = 0; // 音の 1 秒あたりの量（kbps）。分からなければ 0
    int bits = 0;    // 音の細かさ（16・24）。圧縮された形式では 0
    int rate = 0;     // 1 秒あたりの点の数（44100 など）。channels と一緒に、TrackCache には残さない
    int channels = 0;
    bool hasAudio = false;
    bool hasVideo = false; // ジャケットは含まない
    bool hasCover = false;
    QString hdr; // HDR の明るさの決まり（smpte2084 か arib-std-b67）。普通の動画は空
    // 色の決まり（YUV と RGB の対応）が書かれていない動画で、再生する側がみなすもの。書かれていれば空。
    // 大きさから決まるので、大きさを変える時は書き添えないと色がずれる
    QString assumedColor;
    QStringList subtitles; // 中に入っている字幕の形式。並びはファイルの中の順

    // 文字の種類が間違って書かれた曲名などを、読める形に直す。直しようがなければ、そのまま
    static QString mend(const QString &text);
    static QString text(const QByteArray &bytes);
    static QStringList probeArguments(const QString &path);
    static std::optional<MediaInfo> parseProbe(const QByteArray &json);

    // 曲の中に入っている歌詞。無ければ空
    static QString parseLyrics(const QByteArray &json);

    // 1 つのファイルの一部だけを使う時に、-i の前へ置く。end が 0 なら最後まで
    static QStringList rangeArguments(double start, double end);
    static QStringList loudnessArguments(const QString &path, double start = 0, double end = 0);
    static std::optional<Loudness::Track> parseLoudness(const QByteArray &log);

    // -progress の出力から、終わった所までの秒。無ければ空
    static std::optional<double> parseProgress(const QByteArray &output);
};
