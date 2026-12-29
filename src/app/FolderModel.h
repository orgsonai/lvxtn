#pragma once

#include "MediaKind.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QTimer>

#include <memory>

// 左の一覧。フォルダの中の、開けるものだけを並べる。deep なら、絞り込みの言葉で中のフォルダも全部探す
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
    Q_PROPERTY(bool deep READ deep WRITE setDeep NOTIFY deepChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(bool full READ full NOTIFY searchingChanged) // 見つかりすぎて、途中でやめた

public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, UrlRole, KindRole, StampRole, WhereRole };
    enum class Sort { Name, NameDown, New, Old, Big, Small, Kind };
    static constexpr int kMostFound = 5000;

    explicit FolderModel(QObject *parent = nullptr);
    ~FolderModel() override;

    QString path() const { return m_path; }
    QString name() const;
    bool packed() const;
    bool away() const { return m_away; }
    QString filter() const { return m_filter; }
    int count() const { return int(m_shown.size()); }

    bool loading() const { return m_loading; }
    void open(const QString &path);
    void setFilter(const QString &filter);
    bool deep() const { return m_deep; }
    void setDeep(bool deep);
    bool searching() const { return m_search != nullptr; }
    bool full() const { return m_full; }
    // 今出しているのが探した結果で、その中に path がある。開いても、結果を出したままにする
    bool found(const QString &path) const;
    // 並び順は、どの一覧でも同じ。name nameDown new old big small kind
    void setSort(const QString &sort);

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
    void deepChanged();
    void searchingChanged();

private:
    struct Row {
        QString name;
        QString path;
        MediaKind kind;
        qint64 stamp = 0; // 変わった時刻。中身だけが替わった時に、小さな絵を作り直す
        qint64 size = 0;
        QString where = {}; // 探した時の、今のフォルダから見た場所
        bool operator==(const Row &) const = default;
    };
    struct Search; // 別の流れで探しているもの
    static QList<Row> read(const QString &folder);
    static void arrange(QList<Row> &rows);
    static void look(const std::shared_ptr<Search> &search, const QString &folder, const QStringList &words);
    bool digging() const { return m_deep && !m_filter.trimmed().isEmpty() && !packed(); }
    void startSearch();
    void stopSearch();
    void collect();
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
    static Sort s_sort;
    bool m_deep = false;
    bool m_full = false;
    std::shared_ptr<Search> m_search;
    QList<Row> m_found;
    QTimer m_ask;     // 打ち終わるのを少し待つ
    QTimer m_collect; // 見つかった分を受け取る
    int m_round = 0; // 遅れて来た返事を見分ける
};
