#include "FolderModel.h"

#include "Book.h"
#include "Remote.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMutex>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <memory>
#include <utility>

FolderModel::Sort FolderModel::s_sort = FolderModel::Sort::Name;

struct FolderModel::Search {
    std::atomic<bool> stop = false;
    QMutex lock; // 下の 3 つを守る
    QList<Row> rows;
    bool done = false;
    bool full = false;
};

FolderModel::FolderModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(300); // たくさん写している間に、何度も読み直さない
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_refresh, qOverload<>(&QTimer::start));
    connect(&m_refresh, &QTimer::timeout, this, &FolderModel::reload);
    m_ask.setSingleShot(true);
    m_ask.setInterval(250);
    connect(&m_ask, &QTimer::timeout, this, &FolderModel::startSearch);
    m_collect.setInterval(120);
    connect(&m_collect, &QTimer::timeout, this, &FolderModel::collect);
}

FolderModel::~FolderModel()
{
    if (m_search)
        m_search->stop = true;
}

void FolderModel::arrange(QList<Row> &rows)
{
    std::sort(rows.begin(), rows.end(), [sort = s_sort](const Row &a, const Row &b) {
        const bool folderA = a.kind == MediaKind::Folder;
        const bool folderB = b.kind == MediaKind::Folder;
        if (folderA != folderB)
            return folderA;
        if ((sort == Sort::New || sort == Sort::Old) && a.stamp != b.stamp)
            return (a.stamp > b.stamp) == (sort == Sort::New);
        if ((sort == Sort::Big || sort == Sort::Small) && a.size != b.size)
            return (a.size > b.size) == (sort == Sort::Big);
        if (sort == Sort::Kind && a.kind != b.kind)
            return a.kind < b.kind;
        if (sort == Sort::NameDown)
            return a.name != b.name ? Media::naturalLess(b.name, a.name) : b.path < a.path;
        return a.name != b.name ? Media::naturalLess(a.name, b.name) : a.path < b.path;
    });
}

void FolderModel::setSort(const QString &sort)
{
    static const QStringList names{QStringLiteral("name"), QStringLiteral("nameDown"), QStringLiteral("new"), QStringLiteral("old"),
                                   QStringLiteral("big"), QStringLiteral("small"), QStringLiteral("kind")};
    const auto next = Sort(std::max<qsizetype>(0, names.indexOf(sort)));
    if (next == s_sort)
        return;
    s_sort = next;
    if (!packed()) // 本のページは、いつも順番どおり
        arrange(m_rows);
    arrange(m_found);
    show();
}

QString FolderModel::name() const
{
    const QString last = QDir(m_path).dirName();
    return last.isEmpty() ? m_path : last;
}

bool FolderModel::packed() const
{
    return Book::isBook(m_path);
}

QList<FolderModel::Row> FolderModel::read(const QString &folder)
{
    QList<Row> rows;
    if (Book::isBook(folder)) {
        const qint64 stamp = QFileInfo(folder).lastModified().toMSecsSinceEpoch();
        for (const QString &path : Book::images(folder))
            rows.append({path.mid(folder.size() + 1), path, MediaKind::Image, stamp});
        return rows; // もう名前順に並んでいる
    }
    const QFileInfoList found = QDir(folder).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : found) {
        const MediaKind kind = info.isDir() ? MediaKind::Folder : Media::kindOfName(info.fileName());
        if (kind != MediaKind::Other)
            rows.append({info.fileName(), info.absoluteFilePath(), kind, info.lastModified().toMSecsSinceEpoch(), info.isDir() ? 0 : info.size()});
    }
    arrange(rows);
    return rows;
}

QStringList FolderModel::files(const QString &folder, MediaKind kind)
{
    QStringList result;
    const QList<Row> rows = read(folder);
    for (const Row &row : rows) {
        if (row.kind == kind)
            result << row.path;
    }
    return result;
}

void FolderModel::open(const QString &path)
{
    if (m_path == path)
        return;
    if (!m_path.isEmpty())
        m_watcher.removePath(m_path);
    m_path = path;
    m_away = Remote::away(m_path);
    m_rows.clear();
    if (!m_path.isEmpty())
        m_watcher.addPath(m_path);
    m_filter.clear();
    stopSearch();
    emit pathChanged();
    emit filterChanged();
    reload();
}

void FolderModel::reload()
{
    const int round = ++m_round;
    if (m_away && !m_path.isEmpty()) {
        // 返事が遅いこともある。待つ間も、再生と画面は止めない
        setLoading(true);
        show();
        auto rows = std::make_shared<QList<Row>>();
        QThread *thread = QThread::create([rows, path = m_path] { *rows = read(path); });
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        connect(thread, &QThread::finished, this, [this, rows, round] {
            if (round != m_round)
                return;
            m_rows = *rows;
            show();
            setLoading(false);
        });
        thread->start(QThread::LowPriority);
        return;
    }
    setLoading(false);
    m_rows = m_path.isEmpty() ? QList<Row>() : read(m_path);
    show();
}

void FolderModel::setLoading(bool on)
{
    if (std::exchange(m_loading, on) != on)
        emit loadingChanged();
}

void FolderModel::setFilter(const QString &filter)
{
    if (m_filter == filter)
        return;
    m_filter = filter;
    emit filterChanged();
    if (digging()) {
        m_ask.start(); // それまでは、前の結果を出しておく
        return;
    }
    stopSearch();
    show();
}

void FolderModel::setDeep(bool deep)
{
    if (m_deep == deep)
        return;
    m_deep = deep;
    emit deepChanged();
    stopSearch();
    if (digging())
        startSearch();
    else
        show();
}

bool FolderModel::found(const QString &path) const
{
    return digging() && std::any_of(m_shown.cbegin(), m_shown.cend(), [&](const Row &row) { return row.path == path; });
}

// 言葉を全部含む名前のものを探す。リンクの先へは入らない（輪になっていることがある）
void FolderModel::look(const std::shared_ptr<Search> &search, const QString &folder, const QStringList &words)
{
    const QDir top(folder);
    QDirIterator it(folder, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    int count = 0;
    while (!search->stop && it.hasNext()) {
        it.next();
        const QString name = it.fileName();
        if (!std::all_of(words.cbegin(), words.cend(), [&](const QString &word) { return name.contains(word, Qt::CaseInsensitive); }))
            continue;
        const QFileInfo info = it.fileInfo();
        const MediaKind kind = info.isDir() ? MediaKind::Folder : Media::kindOfName(name);
        if (kind == MediaKind::Other)
            continue;
        QString where = top.relativeFilePath(info.absolutePath());
        if (where == QLatin1String("."))
            where.clear();
        const QMutexLocker hold(&search->lock);
        if (++count > kMostFound) {
            search->full = true;
            break;
        }
        search->rows.append({name, info.absoluteFilePath(), kind, info.lastModified().toMSecsSinceEpoch(), info.isDir() ? 0 : info.size(), where});
    }
    const QMutexLocker hold(&search->lock);
    search->done = true;
}

void FolderModel::startSearch()
{
    stopSearch();
    if (!digging())
        return;
    m_search = std::make_shared<Search>();
    QThread *thread = QThread::create([search = m_search, path = m_path, words = m_filter.split(QLatin1Char(' '), Qt::SkipEmptyParts)] {
        look(search, path, words);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start(QThread::LowPriority);
    m_collect.start();
    emit searchingChanged();
}

void FolderModel::stopSearch()
{
    m_ask.stop();
    m_collect.stop();
    m_found.clear();
    m_full = false;
    if (!m_search)
        return;
    m_search->stop = true;
    m_search.reset();
    emit searchingChanged();
}

void FolderModel::collect()
{
    QList<Row> rows;
    bool done = false;
    {
        const QMutexLocker hold(&m_search->lock);
        rows.swap(m_search->rows);
        done = m_search->done;
        m_full = m_search->full;
    }
    m_found << rows;
    if (done) {
        m_collect.stop();
        m_search.reset();
        arrange(m_found);
        if (m_found.size() == m_shown.size() && !m_found.isEmpty()) {
            // 並べ直すだけ。見ている位置を動かさない
            emit layoutAboutToBeChanged();
            m_shown = m_found;
            emit layoutChanged();
        }
    }
    if (done || !rows.isEmpty())
        show();
    if (done)
        emit searchingChanged();
}

void FolderModel::show()
{
    QList<Row> next = m_found;
    for (const Row &row : digging() ? QList<Row>() : m_rows) {
        if (m_filter.isEmpty() || row.name.contains(m_filter, Qt::CaseInsensitive))
            next << row;
    }
    if (next == m_shown)
        return; // 中身が同じなら、選んでいる所や位置を動かさない
    const auto same = [](const Row &a, const Row &b) { return a.path == b.path && a.kind == b.kind; };
    if (std::equal(next.cbegin(), next.cend(), m_shown.cbegin(), m_shown.cend(), same)) {
        for (int i = 0; i < count(); ++i) {
            if (std::exchange(m_shown[i].stamp, next[i].stamp) != next[i].stamp)
                emit dataChanged(index(i), index(i), {StampRole});
        }
        return;
    }
    if (digging() && !m_shown.isEmpty() && next.size() > m_shown.size() && std::equal(m_shown.cbegin(), m_shown.cend(), next.cbegin(), same)) {
        beginInsertRows({}, count(), int(next.size()) - 1); // 探している間は、後ろに足していく
        m_shown = next;
        endInsertRows();
        emit countChanged();
        return;
    }
    beginResetModel();
    m_shown = next;
    endResetModel();
    emit countChanged();
}

QString FolderModel::neighbor(const QString &path, int step, MediaKind kind) const
{
    const auto fits = [kind](const Row &row) {
        return row.kind != MediaKind::Folder && row.kind != MediaKind::Book && (kind == MediaKind::Other || row.kind == kind);
    };
    qsizetype at = -1;
    for (qsizetype i = 0; i < m_shown.size(); ++i) {
        if (m_shown[i].path == path)
            at = i;
    }
    const int direction = step < 0 ? -1 : 1;
    if (at < 0 && direction < 0)
        return {};
    for (qsizetype i = at + direction; i >= 0 && i < m_shown.size(); i += direction) {
        if (fits(m_shown[i]))
            return m_shown[i].path;
    }
    return {};
}

QStringList FolderModel::shown(MediaKind kind) const
{
    QStringList result;
    for (const Row &row : m_shown) {
        if (row.kind == kind)
            result << row.path;
    }
    return result;
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Row &row = m_shown[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return row.name;
    case PathRole:
        return row.path;
    case UrlRole:
        return QUrl::fromLocalFile(row.path);
    case KindRole:
        return Media::kindName(row.kind);
    case StampRole:
        return double(row.stamp);
    case WhereRole:
        return row.where;
    default:
        return {};
    }
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {UrlRole, "url"}, {KindRole, "kind"}, {StampRole, "stamp"}, {WhereRole, "where"}};
}
