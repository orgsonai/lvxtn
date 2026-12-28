#pragma once

#include "MediaKind.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QTimer>

// 左の一覧。フォルダの中の、開けるものだけを名前順に並べる
class FolderModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString name READ name NOTIFY pathChanged)
    Q_PROPERTY(bool packed READ packed NOTIFY pathChanged) // フォルダではなく、ZIP・CBZ の中を見ている
    Q_PROPERTY(bool away READ away NOTIFY pathChanged) // ネットワーク上のフォルダ
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged) // ネットワークの返事を待っている
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, UrlRole, KindRole, StampRole };

    explicit FolderModel(QObject *parent = nullptr);

    QString path() const { return m_path; }
    QString name() const;
    bool packed() const;
    bool away() const { return m_away; }
    QString filter() const { return m_filter; }
    int count() const { return int(m_shown.size()); }

    bool loading() const { return m_loading; }
    void open(const QString &path);
    void setFilter(const QString &filter);

    // path の次（step が負なら前）。kind を渡すと、その種類だけを数える。無ければ空
    QString neighbor(const QString &path, int step, MediaKind kind = MediaKind::Other) const;

    // 今見えている、この種類のファイル
    QStringList shown(MediaKind kind) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    static QStringList files(const QString &folder, MediaKind kind);

signals:
    void pathChanged();
    void filterChanged();
    void countChanged();
    void loadingChanged();

private:
    struct Row {
        QString name;
        QString path;
        MediaKind kind;
        qint64 stamp = 0; // 変わった時刻。中身だけが替わった時に、小さな絵を作り直す
        bool operator==(const Row &) const = default;
    };
    static QList<Row> read(const QString &folder);
    void reload();
    void show();
    void setLoading(bool on);

    QString m_path;
    QString m_filter;
    QList<Row> m_rows;
    QList<Row> m_shown;
    QFileSystemWatcher m_watcher;
    QTimer m_refresh;
    bool m_away = false;
    bool m_loading = false;
    int m_round = 0; // 遅れて来た返事を見分ける
};
