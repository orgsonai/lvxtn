#include "FolderModel.h"

#include "Book.h"
#include "Remote.h"

#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <utility>

FolderModel::FolderModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(300); // たくさん写している間に、何度も読み直さない
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_refresh, qOverload<>(&QTimer::start));
    connect(&m_refresh, &QTimer::timeout, this, &FolderModel::reload);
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
            rows.append({info.fileName(), info.absoluteFilePath(), kind, info.lastModified().toMSecsSinceEpoch()});
    }
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        const bool folderA = a.kind == MediaKind::Folder;
        const bool folderB = b.kind == MediaKind::Folder;
        return folderA != folderB ? folderA : Media::naturalLess(a.name, b.name);
    });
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
    show();
}

void FolderModel::show()
{
    QList<Row> next;
    for (const Row &row : std::as_const(m_rows)) {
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
    default:
        return {};
    }
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {UrlRole, "url"}, {KindRole, "kind"}, {StampRole, "stamp"}};
}
