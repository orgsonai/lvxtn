#include "PictureCache.h"

#include "Book.h"
#include "Spread.h"

#include <QColorSpace>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

QImage decodeOne(const QString &path, QString *error)
{
    Book::Reader reader(path);
    reader->setAutoTransform(true); // 撮った向きに合わせる
    QImage image = reader->read();
    if (image.isNull()) {
        *error = reader->errorString();
        return {};
    }
    // 写真に入っている色の決まり（Display P3 や Adobe RGB）を、画面の標準の色に直す
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    // GPU へそのまま渡せる形。画面の側で変えると、めくるたびに引っかかる
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBX8888);
}

// 2 枚を並べた時の、高い方に高さを揃えた幅
int widthAt(const QSize &size, int height)
{
    return std::max(1, int(std::lround(double(size.width()) * height / size.height())));
}

QImage decode(const QString &path, QString *error)
{
    const QStringList parts = Spread::split(path);
    const QImage left = decodeOne(parts.first(), error);
    if (parts.size() == 1)
        return left;
    const QImage right = decodeOne(parts.at(1), error);
    if (left.isNull() || right.isNull()) {
        if (!left.isNull() || !right.isNull())
            error->clear(); // 片方だけでも見せる
        return left.isNull() ? right : left;
    }
    const int height = std::max(left.height(), right.height());
    const int middle = widthAt(left.size(), height);
    const bool clear = left.hasAlphaChannel() || right.hasAlphaChannel();
    QImage page(middle + widthAt(right.size(), height), height,
                clear ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBX8888);
    if (page.isNull())
        return left; // 大きすぎて置けない
    page.fill(clear ? Qt::transparent : Qt::black);
    QPainter painter(&page);
    const auto fitted = [height](const QImage &image) {
        return image.height() == height
            ? image : image.scaled(widthAt(image.size(), height), height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    painter.drawImage(0, 0, fitted(left));
    painter.drawImage(middle, 0, fitted(right));
    return page;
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
    QString all = path;
    for (const QString &part : Spread::split(path)) {
        const QString book = Book::of(part);
        const QFileInfo file(book.isEmpty() ? part : book);
        all += QLatin1Char('\n') + QString::number(file.lastModified().toMSecsSinceEpoch()) + QLatin1Char('\n')
            + QString::number(file.size());
    }
    return all;
}

QSize PictureCache::sizeOf(const QString &path)
{
    // 見開きの組み合わせを決めるのに、めくるたびに要る
    static QMutex lock;
    static QHash<QString, QSize> known;
    const QStringList parts = Spread::split(path);
    if (parts.size() > 1) {
        const QSize left = sizeOf(parts.at(0));
        const QSize right = sizeOf(parts.at(1));
        if (left.isEmpty() || right.isEmpty())
            return left.isEmpty() ? right : left;
        const int height = std::max(left.height(), right.height());
        return {widthAt(left, height) + widthAt(right, height), height};
    }
    const QString id = key(path);
    {
        const QMutexLocker locker(&lock);
        if (const auto it = known.constFind(id); it != known.cend())
            return *it;
    }
    const auto measure = [&path](bool headOnly) {
        Book::Reader reader(path, headOnly);
        const QSize size = reader->size();
        return reader->transformation() & QImageIOHandler::TransformationRotate90 ? size.transposed() : size;
    };
    QSize size = measure(true);
    if (!size.isValid() && !Book::of(path).isEmpty())
        size = measure(false); // 頭だけでは分からない形式
    const QMutexLocker locker(&lock);
    if (known.size() > 20000)
        known.clear();
    known.insert(id, size);
    return size;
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
    around(files, current, direction, {ReadAhead::Scope::Both, ahead, (ahead * 2 + 4) / 5, memory});
}

void PictureCache::around(const QStringList &files, int current, int direction, const ReadAhead::Settings &settings)
{
    if (current < 0 || current >= files.size() || (settings.ahead <= 0 && settings.scope != ReadAhead::Scope::Memory)) {
        clear();
        return;
    }
    const int round = [this] {
        const QMutexLocker lock(&m_lock);
        return ++m_round;
    }();
    // 大きさを調べるのもファイルを読むので、裏で行う
    m_pool.start([this, files, current, direction, settings, round] {
        const int reach = settings.scope == ReadAhead::Scope::Memory ? farthest : std::max(settings.ahead, settings.behind);
        const qsizetype first = std::max(0, current - reach);
        const QStringList near = files.mid(first, current - first + reach + 1);
        QList<qint64> sizes;
        for (const QString &path : near) {
            const QSize size = sizeOf(path);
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
    constexpr qint64 step = qint64(128) << 20;
    const qint64 free = available();
    // 空きは刻々と変わる。大まかな刻みにして、そのたびに段取りを組み直さないようにする
    return free > 0 ? std::min(most, std::max(step, free / 4 / step * step)) : most / 4;
}

qint64 PictureCache::available()
{
    QFile info(QStringLiteral("/proc/meminfo"));
    if (info.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> rows = info.readAll().split('\n');
        for (const QByteArray &row : rows) {
            if (row.startsWith("MemAvailable:"))
                return row.mid(13).trimmed().split(' ').first().toLongLong() * 1024;
        }
    }
    return 0;
}

std::pair<int, qint64> PictureCache::used() const
{
    const QMutexLocker lock(&m_lock);
    std::pair<int, qint64> all{0, 0};
    for (const Entry &entry : m_entries) {
        if (entry.image.isNull())
            continue;
        ++all.first;
        all.second += entry.image.sizeInBytes();
    }
    return all;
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
