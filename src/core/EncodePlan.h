#pragma once

#include "MediaInfo.h"

#include <QList>
#include <QString>
#include <QStringList>

// まとめて変換の下ごしらえ。どの曲を、どこへ、どんな命令で書き出すかを決める。
// 元のファイルには絶対に書かない
namespace EncodePlan {

struct Format {
    QString id;
    QString label;
    QString suffix;
    QString encoder;
    QString container;
    bool lossless = false;
    bool cover = false; // ジャケットを一緒に入れられる
    QList<int> bitrates; // kbps
    int defaultBitrate = 0;
};

const QList<Format> &formats();
const Format &format(const QString &id); // 知らない名前なら先頭

enum class Existing { Rename, Skip, Overwrite };

struct Settings {
    QString format = QStringLiteral("flac");
    int bitrate = 0;    // 0 は形式ごとの既定
    int sampleRate = 0; // 0 は元のまま
    int bits = 0;       // 0 は自動。可逆の形式だけ
    QString directory;
    QString nameTemplate = QStringLiteral("{番号} {曲名}");
    bool applyGain = true;
    bool copyUnchanged = false; // 形式が同じで音量も変えない曲は、そのまま写す
    bool takeAudioFromVideo = true;
    Existing existing = Existing::Rename;
};

struct Source {
    QString path;
    MediaInfo info;
    double gain = 0;
    double start = 0; // ファイルの一部だけを 1 曲にする時の範囲。end が 0 なら最後まで
    double end = 0;
    bool part() const { return start > 0 || end > 0; }
};

struct Job {
    QString source;
    QString output;
    QString partial; // 書いている途中の名前
    QStringList arguments; // 空なら、そのまま写す
    double duration = 0;
    int row = -1; // 元の並びの何番目か
};

struct Plan {
    QList<Job> jobs;
    int existing = 0; // 保存先に同じ名前があった数
    int skipped = 0;  // 音が無い・動画を飛ばす設定・同じ名前を飛ばす設定
    int lossyAgain = 0; // 圧縮済みの曲を、また圧縮する数
};

Plan make(const QList<Source> &sources, const Settings &settings);

// 使える札: {番号} {曲名} {歌手} {アルバム} {元の名前}
QString fileName(const Source &source, int number, int count, const QString &nameTemplate);

} // namespace EncodePlan
