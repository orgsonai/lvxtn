#pragma once

#include "Lyrics.h"

#include <QColor>
#include <QObject>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>
#include <memory>

class QProcess;

// 今の曲の歌詞とジャケット。曲と同じ名前のファイルを先に見て、無ければ曲の中から読む
class SongDetails : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList lines READ lines NOTIFY lyricsChanged)
    Q_PROPERTY(bool timed READ timed NOTIFY lyricsChanged)
    Q_PROPERTY(QUrl cover READ cover NOTIFY coverChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)

public:
    explicit SongDetails(QObject *parent = nullptr);
    ~SongDetails() override;

    // part は、1 つのファイルを何曲かに分けたうちの 1 曲。歌詞はどの曲のものか分からないので探さない
    void open(const QString &path, bool part = false);

    Q_INVOKABLE void reload(); // 歌詞のファイルが替わった
    const Lyrics &lyrics() const { return m_lyrics; }

    // 曲の中に書いてある名前。まだ読んでいないか、書いていなければ空
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }

    QStringList lines() const { return m_lines; }
    bool timed() const { return m_timed; }
    QUrl cover() const { return m_cover; }
    bool loading() const { return m_process != nullptr; }

    // 秒で受け渡す。再生位置と同じ単位
    Q_INVOKABLE int lineAt(double seconds) const;
    Q_INVOKABLE double startOf(int line) const; // 時刻が無ければ -1
    Q_INVOKABLE bool karaoke(int line) const;
    // 歌った所までを sung、まだの所を rest の色にした StyledText。歌っている途中の文字は中間の色
    Q_INVOKABLE QString colored(int line, double seconds, const QColor &sung, const QColor &rest) const;

    static QString decode(const QByteArray &bytes);

signals:
    void lyricsChanged();
    void coverChanged();
    void loadingChanged();
    void namesChanged();

private:
    void setLyrics(const Lyrics &lyrics);
    void setCover(const QString &file);
    void readInside();
    void readCover();
    void run(const QString &program, const QStringList &arguments,
             std::function<void(bool, const QByteArray &)> done);
    void stop();

    QString m_path;
    QString m_title;
    QString m_artist;
    bool m_part = false;
    Lyrics m_lyrics;
    QStringList m_lines;
    bool m_timed = false;
    QUrl m_cover;
    QString m_folderCover; // 曲の中にジャケットが無い時に使う
    QProcess *m_process = nullptr;
    std::unique_ptr<QTemporaryDir> m_covers; // 取り出したジャケット。終わると消える
    int m_number = 0;
};
