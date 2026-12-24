#include "PictureCache.h"

#include "ReadAhead.h"

#include <QColorSpace>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>

#include <algorithm>
#include <utility>

namespace {

QImage decode(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true); // 撮った向きに合わせる
    reader.setDecideFormatFromContent(true); // 拡張子が違っていても開く
    QImage image = reader.read();
    if (image.isNull()) {
        *error = reader.errorString();
        return {};
    }
    // 写真に入っている色の決まり（Display P3 や Adobe RGB）を、画面の標準の色に直す
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    // GPU へそのまま渡せる形。画面の側で変えると、めくるたびに引っかかる
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBX8888);
}

} // namespace

PictureCache::PictureCache()
{
    m_pool.setMaxThreadCount(2);
    m_pool.setThreadPriority(QThread::LowPriority);
}

PictureCache::~PictureCache()
{
    clear();
    m_pool.waitForDone();
}

PictureCache &PictureCache::shared()
{
    static PictureCache cache;
    return cache;
}

QString PictureCache::key(const QString &path)
{
    const QFileInfo file(path);
    return path + QLatin1Char('\n') + QString::number(file.lastModified().toMSecsSinceEpoch()) + QLatin1Char('\n')
        + QString::number(file.size());
}

QImage PictureCache::get(const QString &path, QString *error)
{
    const QString id = key(path);
    QMutexLocker lock(&m_lock);
    if (m_entries.contains(id)) {
        // ほかで読んでいる途中なら、終わるのを待つ。2 度は読まない。
        // 待つ間に捨てられることがあるので、そのつど探す
        while (m_entries.contains(id) && !m_entries.value(id).ready)
            m_done.wait(&m_lock);
        if (const auto it = m_entries.constFind(id); it != m_entries.cend()) {
            if (error)
                *error = it->error;
            return it->image;
        }
    }
    m_entries.insert(id, {});
    lock.unlock();
    Entry made;
    made.image = decode(path, &made.error);
    made.ready = true;
    lock.relock();
    if (m_wanted.contains(id))
        m_entries.insert(id, made);
    else
        m_entries.remove(id); // 覚えておく分ではない
    m_done.wakeAll();
    if (error)
        *error = made.error;
    return made.image;
}

void PictureCache::around(const QStringList &files, int current, int direction, int ahead, qint64 memory)
{
    if (current < 0 || current >= files.size() || ahead <= 0) {
        clear();
        return;
    }
    const int round = [this] {
        const QMutexLocker lock(&m_lock);
        return ++m_round;
    }();
    // 大きさを調べるのもファイルを読むので、裏で行う
    m_pool.start([this, files, current, direction, ahead, memory, round] {
        const ReadAhead::Settings settings{ReadAhead::Scope::Both, ahead, (ahead * 2 + 4) / 5, memory};
        const int reach = std::max(settings.ahead, settings.behind);
        const qsizetype first = std::max(0, current - reach);
        const QStringList near = files.mid(first, current - first + reach + 1);
        QList<qint64> sizes;
        for (const QString &path : near) {
            const QSize size = QImageReader(path).size();
            sizes << (size.isValid() ? qint64(size.width()) * size.height() * 4 : 0);
        }
        const ReadAhead::Plan plan = ReadAhead::plan(int(current - first), direction, sizes, {}, settings);
        QStringList paths, wanted;
        for (int i : plan.wanted) {
            paths << near[i];
            wanted << key(near[i]);
        }
        {
            const QMutexLocker lock(&m_lock);
            if (round != m_round)
                return; // もう次へめくっている
            m_wanted = wanted;
            m_entries.removeIf([&](const auto &entry) { return entry.value().ready && !wanted.contains(entry.key()); });
        }
        for (const QString &path : std::as_const(paths))
            m_pool.start([this, path, round] { fetch(path, round); });
    });
}

void PictureCache::fetch(const QString &path, int round)
{
    {
        const QMutexLocker lock(&m_lock);
        if (round != m_round || m_entries.contains(key(path)))
            return;
    }
    get(path);
}

void PictureCache::clear()
{
    m_pool.clear();
    const QMutexLocker lock(&m_lock);
    ++m_round;
    m_wanted.clear();
    m_entries.removeIf([](const auto &entry) { return entry.value().ready; });
}

qint64 PictureCache::defaultMemory()
{
    constexpr qint64 most = qint64(2) << 30;
    QFile info(QStringLiteral("/proc/meminfo"));
    if (info.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> rows = info.readAll().split('\n');
        for (const QByteArray &row : rows) {
            if (row.startsWith("MemAvailable:"))
                return std::min(most, row.mid(13).trimmed().split(' ').first().toLongLong() * 1024 / 4);
        }
    }
    return most / 4;
}

QStringList PictureCache::held() const
{
    const QMutexLocker lock(&m_lock);
    QStringList list;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->ready)
            list << it.key().section(QLatin1Char('\n'), 0, 0);
    }
    list.sort();
    return list;
}
