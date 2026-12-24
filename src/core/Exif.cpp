#include "Exif.h"

#include <QList>

#include <array>
#include <functional>

namespace {

constexpr int kOrientation = 0x0112;
constexpr int kExifIfd = 0x8769;
constexpr int kGpsIfd = 0x8825;
constexpr int kMakerNote = 0x927c;
constexpr int kWidth = 0xa002;
constexpr int kHeight = 0xa003;
constexpr int kXmp = 0x02bc;  // 位置が入っていることがある
constexpr int kIptc = 0x83bb;
constexpr int kPhotoshop = 0x8649;

const QByteArray kHead("Exif\0\0", 6);

// TIFF の形の読み書き。どの場所も、はみ出していないか確かめてから触る
class Tiff
{
public:
    explicit Tiff(QByteArray bytes)
        : m(std::move(bytes))
    {
        little = m.startsWith("II");
        ok = m.size() >= 8 && (little || m.startsWith("MM")) && u16(2) == 42;
    }
    bool in(qint64 at, qint64 count) const { return at >= 0 && count >= 0 && at + count <= m.size(); }
    quint32 u16(qint64 at) const
    {
        if (!in(at, 2))
            return 0;
        const auto a = quint8(m[at]), b = quint8(m[at + 1]);
        return little ? a | b << 8 : a << 8 | b;
    }
    quint32 u32(qint64 at) const
    {
        return little ? u16(at) | u16(at + 2) << 16 : u16(at) << 16 | u16(at + 2);
    }
    void put16(qint64 at, quint32 v)
    {
        if (!in(at, 2))
            return;
        m[at] = char(little ? v : v >> 8);
        m[at + 1] = char(little ? v >> 8 : v);
    }
    void put32(qint64 at, quint32 v)
    {
        put16(little ? at : at + 2, v & 0xffff);
        put16(little ? at + 2 : at, v >> 16);
    }
    void wipe(qint64 at, qint64 count)
    {
        if (in(at, count))
            m.replace(at, count, QByteArray(count, '\0'));
    }

    static int unit(int type)
    {
        static constexpr std::array<int, 13> sizes{0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};
        return type >= 0 && type < int(sizes.size()) ? sizes[size_t(type)] : 0;
    }
    int count(qint64 ifd) const { return in(ifd, 2) && in(ifd, 2 + 12 * qint64(u16(ifd)) + 4) ? int(u16(ifd)) : 0; }
    qint64 find(qint64 ifd, int tag) const // 見つからなければ -1
    {
        for (int i = 0; i < count(ifd); ++i) {
            if (int(u16(ifd + 2 + 12 * i)) == tag)
                return ifd + 2 + 12 * i;
        }
        return -1;
    }
    void wipeValue(qint64 entry)
    {
        const qint64 bytes = qint64(u32(entry + 4)) * unit(int(u16(entry + 2)));
        if (bytes > 4)
            wipe(u32(entry + 8), bytes);
    }
    void remove(qint64 ifd, int tag)
    {
        const qint64 entry = find(ifd, tag);
        if (entry < 0)
            return;
        wipeValue(entry);
        const qint64 end = ifd + 2 + 12 * count(ifd) + 4; // 後ろに、次の表の場所が 4 バイト
        const QByteArray rest = m.mid(entry + 12, end - entry - 12);
        put16(ifd, u16(ifd) - 1);
        m.replace(entry, rest.size(), rest);
        wipe(end - 12, 12);
    }
    void wipeIfd(qint64 ifd)
    {
        const int n = count(ifd);
        for (int i = 0; i < n; ++i)
            wipeValue(ifd + 2 + 12 * i);
        if (n > 0)
            wipe(ifd, 2 + 12 * n + 4);
    }
    // 向き。項目が無ければ、最初の表を後ろに作り直して足す
    void setOrientation(int value)
    {
        const qint64 ifd = u32(4);
        const qint64 found = find(ifd, kOrientation);
        if (found >= 0) {
            put16(found + 2, 3);
            put32(found + 4, 1);
            put32(found + 8, 0);
            put16(found + 8, quint32(value));
            return;
        }
        const int n = count(ifd);
        if (m.size() % 2)
            m.append('\0');
        const qint64 fresh = m.size();
        int before = 0; // 番号の小さい順に並べる決まり
        while (before < n && int(u16(ifd + 2 + 12 * before)) < kOrientation)
            ++before;
        const QByteArray old = n > 0 ? m.mid(ifd + 2, 12 * n + 4) : QByteArray(4, '\0');
        m.append(QByteArray(2, '\0') + old.left(12 * before) + QByteArray(12, '\0') + old.mid(12 * before));
        put16(fresh, quint32(n + 1));
        const qint64 entry = fresh + 2 + 12 * before;
        put16(entry, kOrientation);
        put16(entry + 2, 3);
        put32(entry + 4, 1);
        put16(entry + 8, quint32(value));
        put32(4, quint32(fresh));
    }

    QByteArray m;
    bool little = true;
    bool ok = false;
};

QByteArray empty()
{
    return QByteArray("II\x2a\0\x08\0\0\0\0\0\0\0\0\0", 14);
}

void removePlace(Tiff &t)
{
    const qint64 ifd = t.u32(4);
    if (const qint64 gps = t.find(ifd, kGpsIfd); gps >= 0)
        t.wipeIfd(t.u32(gps + 8));
    for (int tag : {kGpsIfd, kXmp, kIptc, kPhotoshop})
        t.remove(ifd, tag);
    if (const qint64 sub = t.find(ifd, kExifIfd); sub >= 0)
        t.remove(t.u32(sub + 8), kMakerNote); // ここにも位置を書くカメラがある
}

// JPEG を区切りごとに。f(種類, 印も含めた全体) が偽なら終わり。絵の始まり（SOS）から後ろは 1 つにまとめる
bool eachSegment(const QByteArray &file, const std::function<bool(int, const QByteArray &)> &f)
{
    if (!file.startsWith("\xff\xd8"))
        return false;
    qsizetype at = 2;
    while (at + 4 <= file.size()) {
        if (quint8(file[at]) != 0xff)
            return false;
        const int marker = quint8(file[at + 1]);
        if (marker == 0xff) { // 詰め物
            ++at;
            continue;
        }
        if (marker == 0xda) {
            f(marker, file.mid(at));
            return true;
        }
        const qsizetype size = quint8(file[at + 2]) << 8 | quint8(file[at + 3]);
        if (size < 2 || at + 2 + size > file.size())
            return false;
        if (!f(marker, file.mid(at, 2 + size)))
            return true;
        at += 2 + size;
    }
    return false;
}

QByteArray segment(const QByteArray &tiff)
{
    const qsizetype size = 2 + kHead.size() + tiff.size();
    if (tiff.isEmpty() || size > 0xffff)
        return {};
    return QByteArray("\xff\xe1") + char(size >> 8) + char(size & 0xff) + kHead + tiff;
}

quint32 big(const QByteArray &b, qsizetype at)
{
    return quint32(quint8(b[at])) << 24 | quint32(quint8(b[at + 1])) << 16 | quint32(quint8(b[at + 2])) << 8 | quint8(b[at + 3]);
}

QByteArray big(quint32 v)
{
    return QByteArray() + char(v >> 24) + char(v >> 16) + char(v >> 8) + char(v);
}

quint32 crc(const QByteArray &bytes)
{
    quint32 c = 0xffffffff;
    for (char b : bytes) {
        c ^= quint8(b);
        for (int i = 0; i < 8; ++i)
            c = c & 1 ? 0xedb88320 ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

const QByteArray kPng("\x89PNG\r\n\x1a\n", 8);

using Matrix = std::array<int, 4>;
// 下が正の座標で、入っている絵を見える向きに直す計算
constexpr std::array<Matrix, 9> kTurns{{{1, 0, 0, 1}, {1, 0, 0, 1}, {-1, 0, 0, 1}, {-1, 0, 0, -1}, {1, 0, 0, -1},
                                        {0, 1, 1, 0}, {0, -1, 1, 0}, {0, -1, -1, 0}, {0, 1, -1, 0}}};

Matrix times(const Matrix &a, const Matrix &b)
{
    return {a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3], a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3]};
}

} // namespace

QByteArray Exif::read(const QByteArray &file)
{
    QByteArray found;
    if (file.startsWith("\xff\xd8")) {
        eachSegment(file, [&](int marker, const QByteArray &all) {
            if (marker == 0xe1 && all.mid(4).startsWith(kHead))
                found = all.mid(4 + kHead.size());
            return found.isEmpty();
        });
    } else if (file.startsWith(kPng)) {
        for (qsizetype at = 8; at + 12 <= file.size() && found.isEmpty();) {
            const qint64 size = big(file, at);
            if (at + 12 + size > file.size())
                break;
            if (file.mid(at + 4, 4) == "eXIf")
                found = file.mid(at + 8, size);
            at += 12 + size;
        }
    } else if (file.startsWith("RIFF") && file.mid(8, 4) == "WEBP") {
        for (qsizetype at = 12; at + 8 <= file.size() && found.isEmpty();) {
            const qint64 size = quint8(file[at + 4]) | quint8(file[at + 5]) << 8 | quint8(file[at + 6]) << 16
                | qint64(quint8(file[at + 7])) << 24;
            if (at + 8 + size > file.size())
                break;
            if (file.mid(at, 4) == "EXIF")
                found = file.mid(at + 8, size);
            at += 8 + size + size % 2;
        }
        if (found.startsWith(kHead))
            found = found.mid(kHead.size());
    }
    return Tiff(found).ok ? found : QByteArray();
}

int Exif::orientation(const QByteArray &tiff)
{
    const Tiff t(tiff);
    if (!t.ok)
        return 1;
    const qint64 entry = t.find(t.u32(4), kOrientation);
    const int value = entry >= 0 ? int(t.u16(entry + 8)) : 1;
    return value >= 1 && value <= 8 ? value : 1;
}

QByteArray Exif::forNewPicture(QByteArray tiff, Keep keep, QSize size)
{
    Tiff t(std::move(tiff));
    if (!t.ok || keep == Keep::None)
        return {};
    const qint64 ifd = t.u32(4);
    const int n = t.count(ifd);
    if (n == 0)
        return {};
    // 小さな見本。編集する前の絵が入っている
    const qint64 next = ifd + 2 + 12 * n;
    if (const qint64 second = t.u32(next); second > 0) {
        const qint64 at = t.find(second, 0x0201);
        const qint64 bytes = t.find(second, 0x0202);
        if (at >= 0 && bytes >= 0)
            t.wipe(t.u32(at + 8), t.u32(bytes + 8));
        t.wipeIfd(second);
        t.put32(next, 0);
    }
    if (const qint64 sub = t.find(ifd, kExifIfd); sub >= 0) {
        const qint64 at = t.u32(sub + 8);
        t.remove(at, kMakerNote);
        for (const auto &[tag, value] : {std::pair(kWidth, size.width()), std::pair(kHeight, size.height())}) {
            if (const qint64 entry = t.find(at, tag); entry >= 0) {
                t.put16(entry + 2, 4);
                t.put32(entry + 4, 1);
                t.put32(entry + 8, quint32(value));
            }
        }
    }
    if (keep == Keep::NoPlace)
        removePlace(t);
    if (t.find(t.u32(4), kOrientation) >= 0)
        t.setOrientation(1);
    return t.m;
}

QByteArray Exif::insert(const QByteArray &file, const QByteArray &tiff)
{
    if (tiff.isEmpty())
        return file;
    if (file.startsWith(kPng) && file.size() > 33) {
        const QByteArray body = "eXIf" + tiff;
        return file.left(33) + big(quint32(tiff.size())) + body + big(crc(body)) + file.mid(33);
    }
    if (!file.startsWith("\xff\xd8"))
        return file;
    // JFIF の印（APP0）がある時は、その後ろに置く
    qsizetype at = 2;
    if (file.size() > 6 && quint8(file[2]) == 0xff && quint8(file[3]) == 0xe0)
        at = 4 + (quint8(file[4]) << 8 | quint8(file[5]));
    return file.left(at) + segment(tiff) + file.mid(at);
}

QByteArray Exif::turnJpeg(const QByteArray &file, int turns, bool flipH, bool flipV, Keep keep)
{
    QByteArray tiff = read(file);
    Matrix now = kTurns[size_t(orientation(tiff))];
    for (int i = 0; i < (turns % 4 + 4) % 4; ++i)
        now = times(kTurns[6], now);
    if (flipH)
        now = times(kTurns[2], now);
    if (flipV)
        now = times(kTurns[4], now);
    int value = 1;
    while (value < 8 && kTurns[size_t(value)] != now)
        ++value;

    Tiff t(tiff.isEmpty() || keep == Keep::None ? empty() : tiff);
    if (keep == Keep::NoPlace)
        removePlace(t);
    t.setOrientation(value);
    const QByteArray exif = segment(t.m);
    if (exif.isEmpty())
        return {};

    QByteArray out("\xff\xd8");
    bool placed = false;
    const bool whole = eachSegment(file, [&](int marker, const QByteArray &all) {
        const bool old = marker == 0xe1 && all.mid(4).startsWith(kHead);
        if (marker != 0xe0 && !placed) {
            out += exif;
            placed = true;
        }
        // 全部は残さない時は、位置を書けるほかの部分（XMP・IPTC・注釈）も外す
        if (old || (keep != Keep::All && (marker == 0xe1 || marker == 0xed || marker == 0xfe)))
            return true;
        out += all;
        return true;
    });
    return whole ? out : QByteArray();
}
