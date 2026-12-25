#include "Remote.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QUrl>

namespace Remote {

namespace {

QString schemeOf(const QString &path)
{
    static const QRegularExpression form(QStringLiteral("^([A-Za-z][A-Za-z0-9+.-]*)://"));
    return form.match(path).captured(1).toLower();
}

QString plain(const QString &url)
{
    QString text = QUrl(withoutPassword(url)).toString(QUrl::FullyDecoded);
    while (text.endsWith(QLatin1Char('/')))
        text.chop(1);
    return text;
}

} // namespace

bool direct(const QString &path)
{
    const QString scheme = schemeOf(path);
    return scheme == QLatin1String("http") || scheme == QLatin1String("https");
}

bool mountable(const QString &path)
{
    static const QStringList all{QStringLiteral("smb"),  QStringLiteral("sftp"),   QStringLiteral("ftp"),    QStringLiteral("ftps"),
                                 QStringLiteral("dav"),  QStringLiteral("davs"),   QStringLiteral("webdav"), QStringLiteral("webdavs"),
                                 QStringLiteral("nfs"),  QStringLiteral("afp")};
    return all.contains(schemeOf(path));
}

bool isAddress(const QString &path)
{
    return direct(path) || mountable(path);
}

bool away(const QString &path)
{
    if (isAddress(path))
        return true;
    if (!path.startsWith(QLatin1Char('/')))
        return false;
    const QByteArray type = QStorageInfo(QFileInfo(path).isDir() ? path : QFileInfo(path).absolutePath()).fileSystemType();
    // 手元のディスクにも fuse のものがある（NTFS など）ので、通信をはさむものだけを挙げる
    for (const char *head : {"nfs", "cifs", "smb", "9p", "afs", "ceph", "davfs", "glusterfs", "fuse.sshfs", "fuse.rclone",
                             "fuse.kio-fuse", "fuse.gvfsd-fuse", "fuse.davfs", "fuse.smbnetfs", "fuse.glusterfs", "fuse.s3fs",
                             "fuse.curlftpfs"}) {
        if (type.startsWith(head))
            return true;
    }
    return false;
}

bool there(const QString &path)
{
    return isAddress(path) || QFileInfo::exists(path);
}

QString tidy(const QString &written)
{
    QString text = written.trimmed();
    if (text.startsWith(QLatin1String("\\\\")))
        text = QLatin1String("smb:") + text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    else if (text.startsWith(QLatin1String("//")))
        text.prepend(QLatin1String("smb:"));
    else if (text.startsWith(QLatin1Char('/')))
        return text; // この PC の中
    else if (!text.isEmpty() && !text.contains(QLatin1String("://")))
        text.prepend(QLatin1String("smb://"));
    if (!isAddress(text))
        return {};
    const QUrl url(text, QUrl::TolerantMode);
    return url.isValid() && !url.host().isEmpty() ? QString::fromLatin1(url.toEncoded()) : QString();
}

QString name(const QString &path)
{
    if (!isAddress(path))
        return QFileInfo(path).fileName();
    const QUrl url(path);
    const QString last = url.path(QUrl::FullyDecoded).section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    return last.isEmpty() ? url.host() : last;
}

QString withoutPassword(const QString &address)
{
    if (!isAddress(address))
        return address;
    QUrl url(address);
    url.setPassword({});
    return QString::fromLatin1(url.toEncoded());
}

QString steady(const QString &path)
{
    if (isAddress(path))
        return withoutPassword(path);
    // KDE: /run/user/1000/kio-fuse-AbCdEf/smb/nas/映画/a.mkv
    static const QRegularExpression kde(QStringLiteral("^/run/user/\\d+/kio-fuse-[^/]+/([a-z0-9]+)/(.+)$"));
    // GNOME: /run/user/1000/gvfs/smb-share:server=nas,share=映画/a.mkv
    static const QRegularExpression gnome(QStringLiteral("^/run/user/\\d+/gvfs/smb-share:server=([^,/]+),share=([^,/]+)(/.*)?$"));
    QString text;
    if (const auto match = kde.match(path); match.hasMatch())
        text = match.captured(1) + QLatin1String("://") + match.captured(2);
    else if (const auto match = gnome.match(path); match.hasMatch())
        text = QLatin1String("smb://") + match.captured(1) + QLatin1Char('/') + match.captured(2) + match.captured(3);
    if (text.isEmpty() || !mountable(text))
        return path;
    // 名前の中の % や ? や # を、区切りと間違えないように、分けてから組む
    const qsizetype slash = text.indexOf(QLatin1Char('/'), text.indexOf(QLatin1String("://")) + 3);
    QUrl url(slash < 0 ? text : text.left(slash));
    if (slash >= 0)
        url.setPath(text.mid(slash), QUrl::DecodedMode);
    url.setPassword({});
    return url.isValid() ? QString::fromLatin1(url.toEncoded()) : path;
}

std::pair<QString, QString> bases(const QString &url, const QString &local)
{
    QStringList from = plain(url).split(QLatin1Char('/'));
    QStringList to = local.split(QLatin1Char('/'));
    while (!to.isEmpty() && to.last().isEmpty())
        to.removeLast();
    // 「smb:」「」「nas」の 3 つは残す
    while (from.size() > 3 && to.size() > 1 && from.last() == to.last()) {
        from.removeLast();
        to.removeLast();
    }
    return {from.join(QLatin1Char('/')), to.join(QLatin1Char('/'))};
}

QString moved(const QString &url, const std::pair<QString, QString> &bases)
{
    const QString text = plain(url);
    if (text != bases.first && !text.startsWith(bases.first + QLatin1Char('/')))
        return {};
    return bases.second + text.mid(bases.first.size());
}

} // namespace Remote
