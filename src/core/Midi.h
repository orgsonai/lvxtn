#pragma once

#include "Lyrics.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>

// MIDI（.mid .midi .kar .rmi）。FFmpeg も libmpv も読めないので、FluidSynth で音にしてから鳴らす。
// 長さ・曲名・歌詞は、ファイルを直接読んで答える
namespace Midi {

bool isMidi(const QString &path);

struct Song {
    double seconds = 0; // 最後の音が止まるまで
    QString title;      // 1 つ目の名前の印
    Lyrics lyrics;      // 歌詞の印（無ければ .kar の文字の印）。音節ごとの時刻付き
};
std::optional<Song> read(const QByteArray &data);

// FluidSynth は、最後の音の後に 2 秒の余韻を付けて書き出す
constexpr double kTail = 2.0;
// ffprobe と同じ形の答え（JSON）。長さは、音にした時の長さ。読めなければ空
QByteArray probe(const QString &path);

// 道具に渡す引数の中の、MIDI のファイル（そのままか「file:」付き）の場所。無ければ -1
int argument(const QStringList &arguments);
// その場所を、別のファイルに替える。「file:」は残す
QStringList swap(QStringList arguments, int index, const QString &file);

// 音色（SoundFont）を探す場所と、見つかったもの（.sf2 .sf3）。同じ実体は 1 つにする
QStringList fontDirs();
QStringList fontFiles(const QStringList &dirs = fontDirs());
// 設定の値（auto か、ファイル）から使う音色を決める。無ければ空
QString pickFont(const QString &chosen, const QStringList &found);
void setFont(const QString &file); // 今使う音色
QString font();

// 音にしたものの置き場。ファイルと音色が同じなら、同じ名前。音色が無ければ空
QString renderedFor(const QString &path, const QString &font);
QString rendered(const QString &path); // 今の音色で
// 音にしたものがあれば、そちら。MIDI でなければ、そのまま
QString source(const QString &path);
// 音にしたものから、元の MIDI へ。知らなければ、そのまま
QString original(const QString &file);
QString cacheDir();
// 音にする時の FluidSynth の引数（32 ビットの小数の WAV）
QStringList renderArguments(const QString &font, const QString &midi, const QString &wav);

} // namespace Midi
