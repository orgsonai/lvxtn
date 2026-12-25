#include "Book.h"

#include "MediaKind.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QStringDecoder>
#include <QtEndian>

#include <algorithm>
#include <memory>
#include <utility>
#include <zlib.h>

namespace Book {

namespace {

struct Entry {
    qint64 at = 0;     // 中の 1 件の始まり
    qint64 packed = 0; // 縮めた大きさ
    qint64 size = 0;
    int method = 0;    // 0 そのまま / 8 deflate
};

struct Index {
    QStringList names; // 名前順
    QHash<QString, Entry> entries;
};

constexpr qint64 mostSize = qint64(512) << 20; // 1 枚がこれより大きいと書いてあれば、壊れているとみなす

quint16 u16(const char *p) { return qFromLittleEndian<quint16>(p); }
quint32 u32(const char *p) { return qFromLittleEndian<quint32>(p); }
quint64 u64(const char *p) { return qFromLittleEndian<quint64>(p); }

QString nameOf(const QByteArray &raw)
{
    QStringDecoder plain(QStringDecoder::Utf8);
    const QString text = plain(raw);
    if (!plain.hasError())
        return text;
    // 日本語の Windows で作ったもの。「UTF-8」の印が付いていても、中身が違うことがある
    QStringDecoder japanese("Shift_JIS");
    if (japanese.isValid()) {
        const QString other = japanese(raw);
        if (!japanese.hasError())
            return other;
    }
    return QString::fromLatin1(raw); // 読めない文字になっても、開けて、別々のものだと分かる
}

bool safe(const QString &name)
{
    const QStringList parts = name.split(QLatin1Char('/'));
    return std::none_of(parts.cbegin(), parts.cend(), [](const QString &part) {
        return part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..") || part == QLatin1String("__MACOSX")
            || part.startsWith(QLatin1String("._")) || part.contains(QChar(0));
    });
}

Index scan(const QString &book)
{
    Index index;
    QFile file(book);
    if (!file.open(QIODevice::ReadOnly))
        return index;
    // 目次の場所は、終わりの印に書いてある。印の後ろには 65535 バイトまでの書き置きが付くことがある
    const qint64 tailAt = std::max<qint64>(0, file.size() - 65557 - 20);
    file.seek(tailAt);
    const QByteArray tail = file.readAll();
    const qsizetype end = tail.lastIndexOf(QByteArrayView("PK\x05\x06", 4));
    if (end < 0 || end + 22 > tail.size())
        return index;
    qint64 size = u32(tail.constData() + end + 12);
    qint64 at = u32(tail.constData() + end + 16);
    // 4 GB を超えるものは、手前に別の印がある（ZIP64）
    if (end >= 20 && u32(tail.constData() + end - 20) == 0x07064b50) {
        file.seek(qint64(u64(tail.constData() + end - 20 + 8)));
        const QByteArray more = file.read(56);
        if (more.size() == 56 && u32(more.constData()) == 0x06064b50) {
            size = qint64(u64(more.constData() + 40));
            at = qint64(u64(more.constData() + 48));
        }
    }
    if (at < 0 || size <= 0 || at > file.size() - size || !file.seek(at))
        return index;
    const QByteArray list = file.read(size);
    for (qsizetype i = 0; i + 46 <= list.size();) {
        const char *row = list.constData() + i;
        if (u32(row) != 0x02014b50)
            break;
        const int flags = u16(row + 8);
        const qsizetype nameSize = u16(row + 28);
        const qsizetype extraSize = u16(row + 30);
        const qsizetype next = i + 46 + nameSize + extraSize + u16(row + 32);
        if (next > list.size())
            break;
        Entry entry;
        entry.method = u16(row + 10);
        entry.packed = u32(row + 20);
        entry.size = u32(row + 24);
        entry.at = u32(row + 42);
        // 32 bit に収まらない値は、後ろに 64 bit で書いてある。並びは 大きさ → 縮めた大きさ → 場所
        for (qsizetype e = 0; e + 4 <= extraSize;) {
            const char *extra = row + 46 + nameSize + e;
            const qsizetype length = u16(extra + 2);
            if (e + 4 + length > extraSize)
                break;
            if (u16(extra) == 1) {
                qsizetype used = 0;
                for (qint64 *value : {&entry.size, &entry.packed, &entry.at}) {
                    if (*value == 0xffffffff && used + 8 <= length) {
                        *value = qint64(u64(extra + 4 + used));
                        used += 8;
                    }
                }
            }
            e += 4 + length;
        }
        QString name = nameOf(QByteArray(row + 46, nameSize));
        name.replace(QLatin1Char('\\'), QLatin1Char('/')); // 古い Windows のソフトで作ったもの
        i = next;
        const bool locked = flags & 1;
        if (locked || (entry.method != 0 && entry.method != 8) || entry.size <= 0 || entry.size > mostSize || entry.packed <= 0
            || entry.at < 0 || entry.packed > file.size() || !safe(name) || Media::kindOfName(name) != MediaKind::Image
            || index.entries.contains(name))
            continue;
        index.entries.insert(name, entry);
        index.names << name;
    }
    std::sort(index.names.begin(), index.names.end(), Media::naturalLess);
    return index;
}

// 目次は、めくるたびに要る。最後に使ったいくつかを覚えておく
std::shared_ptr<const Index> indexOf(const QString &book)
{
    struct Known {
        QString key;
        std::shared_ptr<const Index> index;
    };
    static QMutex lock;
    static QList<Known> known;
    const QFileInfo info(book);
    const QString key = book + QLatin1Char('\n') + QString::number(info.lastModified().toMSecsSinceEpoch()) + QLatin1Char('\n')
        + QString::number(info.size());
    const QMutexLocker locker(&lock);
    for (const Known &one : std::as_const(known)) {
        if (one.key == key)
            return one.index;
    }
    auto index = std::make_shared<const Index>(scan(book));
    known.prepend({key, index});
    if (known.size() > 4)
        known.removeLast();
    return index;
}

bool named(const QString &path)
{
    return path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".cbz"), Qt::CaseInsensitive);
}

QByteArray inflated(const QByteArray &packed, qint64 size, bool whole)
{
    QByteArray out(size, Qt::Uninitialized);
    z_stream stream = {};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return {};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(packed.constData()));
    stream.avail_in = uInt(packed.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    const int result = inflate(&stream, Z_SYNC_FLUSH);
    const qint64 made = out.size() - qint64(stream.avail_out);
    inflateEnd(&stream);
    if (whole ? made != size : (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR))
        return {};
    out.truncate(made);
    return out;
}

} // namespace

bool isBook(const QString &path)
{
    return named(path) && QFileInfo(path).isFile();
}

QStringList images(const QString &book)
{
    if (!isBook(book))
        return {};
    QStringList list;
    const auto index = indexOf(book);
    for (const QString &name : index->names)
        list << book + QLatin1Char('/') + name;
    return list;
}

QString of(const QString &path)
{
    for (qsizetype slash = path.indexOf(QLatin1Char('/'), 1); slash > 0; slash = path.indexOf(QLatin1Char('/'), slash + 1)) {
        const QString front = path.left(slash);
        if (isBook(front))
            return front;
    }
    return {};
}

QString folderOf(const QString &path)
{
    const QString book = of(path);
    return book.isEmpty() ? QFileInfo(path).absolutePath() : book;
}

bool exists(const QString &path)
{
    const QString book = of(path);
    return book.isEmpty() ? QFileInfo::exists(path) : indexOf(book)->entries.contains(path.mid(book.size() + 1));
}

QByteArray read(const QString &path, qint64 most)
{
    const QString book = of(path);
    if (book.isEmpty())
        return {};
    const auto index = indexOf(book);
    const auto entry = index->entries.constFind(path.mid(book.size() + 1));
    QFile file(book);
    if (entry == index->entries.cend() || !file.open(QIODevice::ReadOnly) || !file.seek(entry->at))
        return {};
    // 目次とは別に、中身の前にも名前などが付いている。長さは目次と違うことがある
    const QByteArray head = file.read(30);
    if (head.size() != 30 || u32(head.constData()) != 0x04034b50
        || !file.seek(entry->at + 30 + u16(head.constData() + 26) + u16(head.constData() + 28)))
        return {};
    const bool whole = most <= 0 || most >= entry->size;
    const qint64 size = whole ? entry->size : most;
    if (entry->method == 0) {
        const QByteArray data = file.read(size);
        return data.size() == size ? data : QByteArray();
    }
    // 縮まない絵では、縮めた後の方が少し大きいことがある
    const QByteArray packed = file.read(whole ? entry->packed : std::min(entry->packed, size + 1024));
    return inflated(packed, size, whole);
}

std::unique_ptr<QIODevice> open(const QString &path)
{
    if (of(path).isEmpty()) {
        auto file = std::make_unique<QFile>(path);
        return file->open(QIODevice::ReadOnly) ? std::move(file) : nullptr;
    }
    const QByteArray data = read(path);
    if (data.isEmpty())
        return nullptr;
    auto buffer = std::make_unique<QBuffer>();
    buffer->setData(data);
    buffer->open(QIODevice::ReadOnly);
    return buffer;
}

QString fileOf(const QString &path)
{
    const QString book = of(path);
    return book.isEmpty() ? path : book;
}

Reader::Reader(const QString &path, bool headOnly)
{
    if (of(path).isEmpty()) {
        m_reader.setFileName(path);
    } else {
        m_data.setData(read(path, headOnly ? 256 * 1024 : 0));
        m_data.open(QIODevice::ReadOnly);
        m_reader.setDevice(&m_data);
    }
    m_reader.setDecideFormatFromContent(true); // 拡張子が違っていても開く
}

} // namespace Book
