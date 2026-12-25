#include "Apng.h"

#include "Book.h"

#include <QColorSpace>
#include <QPainter>
#include <QtEndian>

#include <array>

namespace {

const QByteArray kSignature("\x89PNG\r\n\x1a\n", 8);
constexpr int kLargestSide = 16384;
constexpr qint64 kLargestArea = 100'000'000;
constexpr qint64 kLargestCommon = 16 * 1024 * 1024;

quint32 number(const QByteArray &bytes, int at)
{
    return qFromBigEndian<quint32>(bytes.constData() + at);
}

QByteArray bytesOf(quint32 value)
{
    QByteArray bytes(4, Qt::Uninitialized);
    qToBigEndian(value, bytes.data());
    return bytes;
}

quint32 crc(const QByteArray &bytes)
{
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 n = 0; n < 256; ++n) {
            quint32 c = n;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xedb88320U ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    quint32 c = 0xffffffffU;
    for (const char byte : bytes)
        c = table[(c ^ quint8(byte)) & 0xff] ^ (c >> 8);
    return ~c;
}

QByteArray chunk(const char *type, const QByteArray &data)
{
    const QByteArray body = type + data;
    return bytesOf(quint32(data.size())) + body + bytesOf(crc(body));
}

// 区切りを 1 つずつ渡す。偽を返したら止まる
template<typename Visit>
void eachChunk(QIODevice &file, Visit visit)
{
    if (file.read(8) != kSignature)
        return;
    while (true) {
        const QByteArray head = file.read(8);
        if (head.size() != 8)
            return;
        const qint64 size = number(head, 0);
        const qint64 at = file.pos();
        if (at + size + 4 > file.size() || !visit(head.mid(4), at, size) || !file.seek(at + size + 4))
            return;
    }
}

} // namespace

bool Apng::moves(const QString &path)
{
    std::unique_ptr<QIODevice> file;
    if (Book::of(path).isEmpty()) {
        file = Book::open(path);
    } else {
        // めくるたびに調べるので、大きな絵を全部は取り出さない。印は絵のデータより前にある
        auto head = std::make_unique<QBuffer>();
        head->setData(Book::read(path, 256 * 1024));
        head->open(QIODevice::ReadOnly);
        file = std::move(head);
    }
    if (!file)
        return false;
    bool found = false;
    eachChunk(*file, [&](const QByteArray &type, qint64, qint64 size) {
        if (type == "acTL" && size == 8)
            found = number(file->read(8), 0) > 1;
        return !found && type != "IDAT";
    });
    return found;
}

Apng::Apng(const QString &path)
    : m_file(Book::open(path))
{
    if (m_file)
        scan();
}

void Apng::scan()
{
    QRect whole;
    bool started = false; // 最初の fcTL より前の絵は、動かせないアプリのための 1 枚
    eachChunk(*m_file, [&](const QByteArray &type, qint64 at, qint64 size) {
        if (type == "IHDR") {
            m_header = m_file->read(size);
            if (size != 13)
                return false;
            const quint32 w = number(m_header, 0), h = number(m_header, 4);
            if (w == 0 || h == 0 || w > kLargestSide || h > kLargestSide || qint64(w) * h > kLargestArea)
                return false;
            whole = QRect(0, 0, int(w), int(h));
        } else if (whole.isEmpty()) {
            return false;
        } else if (type == "fcTL") {
            const QByteArray c = m_file->read(size);
            if (size != 26)
                return false;
            const quint32 w = number(c, 4), h = number(c, 8), x = number(c, 12), y = number(c, 16);
            // 絵の外へはみ出すものは、壊れている
            if (w == 0 || h == 0 || w > quint32(whole.width()) || h > quint32(whole.height())
                || x > quint32(whole.width()) - w || y > quint32(whole.height()) - h)
                return false;
            Frame frame;
            frame.rect = QRect(int(x), int(y), int(w), int(h));
            const int top = qFromBigEndian<quint16>(c.constData() + 20);
            const int bottom = qFromBigEndian<quint16>(c.constData() + 22);
            frame.delay = top * 1000 / (bottom ? bottom : 100);
            frame.dispose = quint8(c[24]);
            frame.over = c[25] == 1;
            started = true;
            m_frames << frame;
        } else if (type == "IDAT") {
            if (started)
                m_frames.last().parts << Part{at, size};
        } else if (type == "fdAT") {
            if (started && size > 4)
                m_frames.last().parts << Part{at + 4, size - 4}; // 頭の 4 つは通し番号
        } else if (type != "acTL" && type != "IEND" && !started && m_common.size() + size < kLargestCommon) {
            m_common += chunk(type.constData(), m_file->read(size));
        }
        return type != "IEND";
    });
    while (!m_frames.isEmpty() && m_frames.last().parts.isEmpty())
        m_frames.removeLast(); // 途中で切れたファイル
}

QImage Apng::picture(const Frame &frame)
{
    QByteArray png = kSignature + chunk("IHDR", bytesOf(quint32(frame.rect.width())) + bytesOf(quint32(frame.rect.height())) + m_header.mid(8))
        + m_common;
    for (const Part &part : frame.parts) {
        if (!m_file->seek(part.at))
            return {};
        png += chunk("IDAT", m_file->read(part.size));
    }
    return QImage::fromData(png + chunk("IEND", {}), "PNG");
}

bool Apng::read(QImage *image, int *delay)
{
    if (m_next >= m_frames.size())
        return false;
    if (m_next == 0) {
        m_canvas = QImage(int(number(m_header, 0)), int(number(m_header, 4)), QImage::Format_ARGB32_Premultiplied);
        m_canvas.fill(Qt::transparent);
    } else {
        const Frame &last = m_frames.at(m_next - 1);
        if (last.dispose == 2 && !m_before.isNull()) {
            m_canvas = m_before;
        } else if (last.dispose != 0) { // 1 コマ目の「前の絵」は、何も無い所
            QPainter painter(&m_canvas);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(last.rect, Qt::transparent);
        }
    }
    const Frame &frame = m_frames.at(m_next);
    const QImage part = picture(frame);
    if (part.size() != frame.rect.size())
        return false;
    m_before = frame.dispose == 2 && m_next > 0 ? m_canvas.copy() : QImage();
    QPainter painter(&m_canvas);
    painter.setCompositionMode(frame.over ? QPainter::CompositionMode_SourceOver : QPainter::CompositionMode_Source);
    painter.drawImage(frame.rect, part);
    painter.end();
    m_canvas.setColorSpace(part.colorSpace());
    ++m_next;
    *image = m_canvas;
    *delay = frame.delay;
    return true;
}
