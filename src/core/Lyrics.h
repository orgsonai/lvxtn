#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// 歌詞の読み書き。行ごとの時刻（LRC）と、文字ごとの時刻（拡張 LRC）を扱う。
// 時刻はすべてミリ秒。-1 は「時刻なし」
struct Lyrics {
    struct Part {
        qint64 start = -1;
        QString text;
        bool operator==(const Part &) const = default;
    };
    struct Line {
        qint64 start = -1;
        qint64 end = -1;   // 行の最後に書かれた終わりの時刻
        QList<Part> parts; // 文字ごとの時刻が無い行は 1 つだけ
        QString text() const;
        bool operator==(const Line &) const = default;
    };

    QList<Line> lines;

    bool timed() const;
    // その時刻に歌っている行。まだ始まっていなければ -1
    int lineAt(qint64 time) const;
    // その行のどこまで色を進めるか（文字数。端数は 1 文字の途中）。
    // 文字ごとの時刻が無い行は、歌っている間ずっと行全体
    double sungCharacters(int line, qint64 time) const;

    static Lyrics parse(const QString &text);
    static Lyrics parseSrt(const QString &text);
    static Lyrics parseAss(const QString &text); // \k の印があれば、文字ごとの時刻にする
    // 拡張子で読み方を選ぶ。知らないものは parse
    static Lyrics parseFile(const QString &text, const QString &suffix);
    // karaoke を切ると、行の時刻だけを書く
    QString toLrc(bool karaoke = true) const;

    // 文字コードを見分ける（UTF-8・Shift_JIS・EUC-JP の順に試す）。印が付いていればそれ。どれでもなければ空
    static QByteArray guessEncoding(const QByteArray &bytes);
    // その文字コードで読む。空なら見分けてから。見分けられなければ、この PC の文字コード
    static QString decode(const QByteArray &bytes, const QByteArray &encoding = {});

    // 音楽ファイルと同じ名前の歌詞を探す時の順番（朝.flac → 朝.lrc, 朝.txt …）
    static QStringList candidateNames(const QString &musicFileName);
};
