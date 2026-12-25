#pragma once

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QString>
#include <QtEndian>

#include <utility>

// 試験用。縮めずに入れるだけの ZIP を作る。CRC は、読む側が見ないので 0
inline bool writeZip(const QString &path, const QList<std::pair<QString, QByteArray>> &files)
{
    const auto number = [](auto value) {
        QByteArray bytes(sizeof value, Qt::Uninitialized);
        qToLittleEndian(value, bytes.data());
        return bytes;
    };
    QByteArray body, list;
    for (const auto &[name, data] : files) {
        const QByteArray raw = name.toUtf8();
        const QByteArray common = number(quint16(20)) + number(quint16(0x800)) + number(quint16(0)) + number(quint32(0)) + number(quint32(0))
            + number(quint32(data.size())) + number(quint32(data.size())) + number(quint16(raw.size())) + number(quint16(0));
        list += QByteArray("PK\x01\x02", 4) + number(quint16(20)) + common + number(quint16(0)) + number(quint16(0)) + number(quint16(0))
            + number(quint32(0)) + number(quint32(body.size())) + raw;
        body += QByteArray("PK\x03\x04", 4) + common + raw + data;
    }
    const quint16 count = quint16(files.size());
    const QByteArray end = QByteArray("PK\x05\x06", 4) + number(quint32(0)) + number(count) + number(count) + number(quint32(list.size()))
        + number(quint32(body.size())) + number(quint16(0));
    QFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(body + list + end) > 0;
}
