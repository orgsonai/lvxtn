#pragma once

#include "MediaInfo.h"

#include <QCoreApplication>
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

// 動画のまま変換する時の入れ物と、中に入れられる映像の形式
struct Container {
    QString id; // mp4 / mkv / webm。拡張子も同じ
    QString label;
    QString muxer;
    QStringList codecs; // h264 / hevc / av1 / vp9。先頭が最初の値
};
const QList<Container> &containers();
const Container &container(const QString &id); // 知らない名前なら先頭

enum class Movies { Audio, Convert, Skip }; // 音だけ取り出す / 動画のまま変換 / 飛ばす
// 元のまま / 一覧の「音量を揃える」と同じ / 決めた大きさに揃える / 決めた量だけ動かす
enum class Level { Keep, List, Target, Shift };
enum class Existing { Rename, Skip, Overwrite };

struct Settings {
    QString format = QStringLiteral("flac");
    int bitrate = 0;    // 0 は元に合わせる
    int sampleRate = 0; // 0 は元のまま
    int bits = 0;       // 0 は元に合わせる。可逆の形式だけ
    QString directory;
    QString nameTemplate = QCoreApplication::translate("EncodePlan", "{番号} {曲名}");
    Level level = Level::List;
    double levelAt = -16; // Target の時に揃える大きさ（LUFS）
    double levelBy = 0;   // Shift の時に動かす量（dB）
    bool copyUnchanged = false; // 形式が同じで音量も変えない曲は、そのまま写す
    Movies movies = Movies::Audio;
    QString movieContainer = QStringLiteral("mp4");
    QString movieCodec = QStringLiteral("h264");
    int movieQuality = 1; // 0 きれい、1 ふつう、2 小さく
    int movieHeight = 0;  // 短い辺をこの大きさまで縮める。0 は元のまま。大きくはしない
    QString movieShader; // AI で縦横 2 倍に描き直す時の、シェーダーの場所。空なら描き直さない
    bool movieGpu = false; // NVIDIA の GPU で作る
    Existing existing = Existing::Rename;
};

struct Source {
    QString path;
    MediaInfo info;
    double gain = 0; // 一覧の「音量を揃える」で決めた量
    double start = 0; // ファイルの一部だけを 1 曲にする時の範囲。end が 0 なら最後まで
    double end = 0;
    std::optional<Loudness::Track> loudness; // 測ってあれば
    QString graph;            // 曲の編集の filter_complex。出口は [out]。音量の部品も中に入っている
    bool dropLyrics = false;  // 中の歌詞を写さない
    bool part() const { return start > 0 || end > 0; }
};

struct Job {
    QString source;
    QString output;
    QString partial; // 書いている途中の名前
    QStringList arguments; // 空なら、そのまま写す
    double duration = 0;
    bool movie = false; // 動画のまま。重いので 1 本ずつ動かす
    int row = -1; // 元の並びの何番目か
};

struct Plan {
    QList<Job> jobs;
    int existing = 0; // 保存先に同じ名前があった数
    int skipped = 0;  // 音が無い・動画を飛ばす設定・同じ名前を飛ばす設定
    int movies = 0;    // 並びにある動画の数。飛ばすものも含む
    int lostSubtitles = 0; // 入れ物が対応していなくて、入れられない字幕の数
    int lossyAgain = 0; // 圧縮済みの曲を、また圧縮する数
};

// ffmpeg の部品の設定に、ファイルの場所を書く時の形。記号をそのまま渡すと、区切りと取り違える
QString filterPath(const QString &path);

// 元に合わせた音質（kbps）。圧縮された曲は、元と同じか、別の形式なら元より上げない。
// 元が圧縮されていない時と、分からない時は、形式の最初の値。可逆の形式なら 0
int bitrateFor(const MediaInfo &info, const Format &format);
// 音の形式・細かさ・音質を決める命令。info は元の音
QStringList encodeArguments(const MediaInfo &info, const Settings &settings);
// 曲 1 つを output へ書く ffmpeg の命令
QStringList songArguments(const Source &source, const Settings &settings, const QString &output);
// 音量を動かす ffmpeg の部品。動かさないなら空
QString levelFilter(const Source &source, const Settings &settings);

Plan make(const QList<Source> &sources, const Settings &settings);

// 使える札: {番号} {曲名} {歌手} {アルバム} {元の名前}
// 英語の {number} {title} {artist} {album} {name} も同じ
QString fileName(const Source &source, int number, int count, const QString &nameTemplate);

} // namespace EncodePlan
