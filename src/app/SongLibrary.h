#pragma once

#include "TaskPool.h"

#include <QAbstractListModel>
#include <QSet>
#include <QTimer>
#include <QUrl>

class QThread;

// 登録したフォルダの曲を、アーティスト・アルバム・言葉で探す。
// 曲名などは一度だけ読み、library.json に覚える
class SongLibrary : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(QString by READ by WRITE setBy NOTIFY placeChanged) // artist / album。何で並べるか
    Q_PROPERTY(QString inside READ inside NOTIFY placeChanged)     // 開いているアーティストかアルバムの名前。無ければ空
    Q_PROPERTY(QString words READ words WRITE setWords NOTIFY placeChanged)
    Q_PROPERTY(int songCount READ songCount NOTIFY songsChanged)
    Q_PROPERTY(int left READ left NOTIFY songsChanged) // 曲名などをまだ読んでいない数
    Q_PROPERTY(bool scanning READ scanning NOTIFY songsChanged)

public:
    enum Role { KindRole = Qt::UserRole + 1, TextRole, SubRole, CountRole, PathRole, PlaceRole };

    struct Song {
        QString path;
        QString stamp; // 大きさと変わった時刻。違えば読み直す
        QString title;
        QString artist;
        QString albumArtist; // 何人もの曲が入ったアルバムの、代表の名前
        QString album;
        int disc = 0;
        int track = 0;
        bool read = false;
    };
    struct Row {
        QString kind; // artist / album / heading / song
        QString text;
        QString sub;
        int count = 0;
        QString path;
        QString place; // 開く時の名前
        bool operator==(const Row &) const = default;
    };

    explicit SongLibrary(const QString &file, QObject *parent = nullptr);
    ~SongLibrary() override;

    QStringList folders() const { return m_folders; }
    QString by() const { return m_by; }
    QString inside() const { return m_insideName; }
    QString words() const { return m_words; }
    int songCount() const { return int(m_songs.size()); }
    int left() const { return m_left; }
    bool scanning() const { return m_scan != nullptr; }
    void setBy(const QString &by);
    void setWords(const QString &words);

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(const QString &folder); // 登録を外すだけ。ファイルには触らない
    Q_INVOKABLE void start(); // 開いた時に呼ぶ。1 回目だけ、フォルダを見直す
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void enter(const QString &place);
    Q_INVOKABLE void leave();
    // 今見えている曲を、上から順に
    Q_INVOKABLE QStringList shownSongs() const;
    Q_INVOKABLE QStringList songsAt(int row) const; // その行の曲。見出しなら、その下の全部

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    static Song readTags(Song song, const QByteArray &json);
    // 全角と半角、ひらがなとカタカナ、大文字と小文字を同じに見る
    static QString plain(const QString &text);
    static QList<Row> rows(const QList<Song> &songs, const QString &by, const QString &inside, const QString &words);
    static QString albumPlace(const Song &song);
    static QStringList songsIn(const QList<Row> &rows);

signals:
    void foldersChanged();
    void placeChanged();
    void songsChanged();

private:
    void found(const QHash<QString, QString> &files, const QStringList &looked);
    void readNext();
    void show();
    void save();

    QString m_file;
    QStringList m_folders;
    QList<Song> m_songs;
    QList<Row> m_rows;
    QString m_by = QStringLiteral("artist");
    QString m_inside;
    QString m_insideName;
    QString m_words;
    int m_left = 0;
    QSet<QString> m_asked; // 読むのを頼んである曲
    bool m_started = false;
    bool m_again = false;
    QThread *m_scan = nullptr;
    TaskPool m_pool;
    QTimer m_later; // 読んでいる途中の書き直しをまとめる
};
