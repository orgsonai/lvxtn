#include "SmbStream.h"

#include "MediaKind.h"
#include "Remote.h"

#include <QFile>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QUrl>

#include <mpv/client.h>
#include <mpv/stream_cb.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#ifdef LVXTN_SMB
#include <sys/statvfs.h>
#include <sys/time.h>
#include <utime.h>
extern "C" { // 見出しの一部に、C++ から呼ぶための印が無い
#include <libsmbclient.h>
}
#endif

namespace {

const QByteArray kScheme = QByteArrayLiteral("lvxtnsmb");
constexpr int64_t kChunk = 1 << 20; // 一度に頼む量。小さいと、返事を待つ時間ばかりになる
constexpr int kTimeout = 10000;     // ミリ秒

struct Login {
    QString user;
    QString password;
};

QMutex guard;
QMutex turn; // libsmbclient は、同時に 2 つのスレッドから使えない。タブが分かれていても、順番に使う
QHash<QString, Login> logins; // NAS の名前から
std::function<void(const QString &, const QString &)> denied;

// 読み手 1 つ分。同時に 2 つのスレッドから呼ばれることは無い
struct Reader {
    int fd = -1; // つないであるフォルダの側から読む時
#ifdef LVXTN_SMB
    SMBCCTX *context = nullptr;
    SMBCFILE *file = nullptr;
#endif
    Login login;
    int64_t size = 0;
    int64_t at = 0;        // 次に渡す所
    int64_t held = 0;      // buffer の頭の場所
    int64_t filled = 0;
    std::vector<char> buffer;

    int64_t fetch(int64_t from, char *to, int64_t count)
    {
#ifdef LVXTN_SMB
        if (file) {
            const QMutexLocker lock(&turn);
            if (smbc_getFunctionLseek(context)(context, file, off_t(from), SEEK_SET) < 0)
                return -1;
            return smbc_getFunctionRead(context)(context, file, to, size_t(count));
        }
#endif
        return ::pread(fd, to, size_t(count), off_t(from));
    }
    ~Reader()
    {
        if (fd >= 0)
            ::close(fd);
#ifdef LVXTN_SMB
        const QMutexLocker lock(&turn);
        if (file)
            smbc_getFunctionClose(context)(context, file);
        if (context)
            smbc_free_context(context, 1);
#endif
    }
};

#ifdef LVXTN_SMB
void give(SMBCCTX *context, const char *, const char *, char *, int, char *user, int userRoom, char *password, int passwordRoom)
{
    const auto *reader = static_cast<const Reader *>(smbc_getOptionUserData(context));
    qstrncpy(user, reader->login.user.toUtf8().constData(), size_t(userRoom));
    qstrncpy(password, reader->login.password.toUtf8().constData(), size_t(passwordRoom));
}

bool openDirect(Reader &reader, const QString &address)
{
    QUrl url(address);
    const QString host = url.host();
    bool known = false;
    {
        const QMutexLocker lock(&guard);
        const auto found = logins.constFind(host);
        known = found != logins.constEnd();
        if (known)
            reader.login = *found;
    }
    if (!known)
        reader.login = {QStringLiteral("guest"), {}};
    const QString asked = url.userName();
    url.setUserInfo({});

    const QMutexLocker mine(&turn);
    reader.context = smbc_new_context();
    if (!reader.context)
        return false;
    smbc_setDebug(reader.context, 0);
    smbc_setTimeout(reader.context, kTimeout);
    smbc_setOptionUserData(reader.context, &reader);
    smbc_setFunctionAuthDataWithContext(reader.context, give);
    smbc_setOptionProtocols(reader.context, "SMB2", "SMB3");
    if (!smbc_init_context(reader.context))
        return false;
    // 名前の中の % は、libsmbclient の側で元に戻される
    reader.file = smbc_getFunctionOpen(reader.context)(reader.context, url.toEncoded().constData(), O_RDONLY, 0);
    if (!reader.file) {
        const int why = errno;
        if (why == EACCES || why == EPERM) {
            // 鍵をかけたまま知らせる。知らせている間に、相手が消えないように
            const QMutexLocker lock(&guard);
            const auto now = logins.constFind(host);
            if (now != logins.constEnd() && now->user == reader.login.user && now->password == reader.login.password)
                logins.erase(now); // 間違っていた。待つ間に答え直した分は残す
            if (denied)
                denied(host, asked);
        }
        return false;
    }
    struct stat info = {};
    if (smbc_getFunctionFstat(reader.context)(reader.context, reader.file, &info) < 0) {
        smbc_getFunctionClose(reader.context)(reader.context, reader.file);
        reader.file = nullptr;
        return false;
    }
    reader.size = info.st_size;
    return true;
}
#endif

int64_t readSome(void *cookie, char *to, uint64_t count)
{
    auto *reader = static_cast<Reader *>(cookie);
    if (reader->at >= reader->size)
        return 0;
    if (reader->at < reader->held || reader->at >= reader->held + reader->filled) {
        const int64_t got = reader->fetch(reader->at, reader->buffer.data(), kChunk);
        reader->held = reader->at;
        reader->filled = std::max<int64_t>(0, got);
        if (got <= 0)
            return got < 0 ? -1 : 0;
    }
    const int64_t ready = std::min<int64_t>(reader->held + reader->filled - reader->at, int64_t(count));
    std::memcpy(to, reader->buffer.data() + (reader->at - reader->held), size_t(ready));
    reader->at += ready;
    return ready;
}

int64_t seekTo(void *cookie, int64_t offset)
{
    auto *reader = static_cast<Reader *>(cookie);
    if (offset < 0 || offset > reader->size)
        return MPV_ERROR_GENERIC;
    reader->at = offset;
    return offset;
}

int64_t sizeOf(void *cookie)
{
    return static_cast<Reader *>(cookie)->size;
}

void closeIt(void *cookie)
{
    delete static_cast<Reader *>(cookie);
}

int openIt(void *, char *uri, mpv_stream_cb_info *info)
{
    const QString local = SmbStream::local(QString::fromUtf8(uri));
    auto reader = std::make_unique<Reader>();
    bool ready = false;
#ifdef LVXTN_SMB
    ready = openDirect(*reader, Remote::steady(local));
#endif
    if (!ready) {
        reader->fd = ::open(QFile::encodeName(local).constData(), O_RDONLY | O_CLOEXEC);
        reader->size = reader->fd < 0 ? -1 : int64_t(::lseek(reader->fd, 0, SEEK_END));
        if (reader->size < 0)
            return MPV_ERROR_LOADING_FAILED;
    }
    reader->buffer.resize(size_t(kChunk));
    info->read_fn = readSome;
    info->seek_fn = seekTo;
    info->size_fn = sizeOf;
    info->close_fn = closeIt;
    info->cookie = reader.release();
    return 0;
}

} // namespace

bool SmbStream::usable()
{
#ifdef LVXTN_SMB
    return true;
#else
    return false;
#endif
}

void SmbStream::attach(mpv_handle *handle)
{
    if (usable())
        mpv_stream_cb_add_ro(handle, kScheme.constData(), nullptr, openIt);
}

bool SmbStream::handles(const QString &local)
{
    return usable() && local.startsWith(QLatin1Char('/')) && Remote::steady(local).startsWith(QLatin1String("smb://"))
        && Media::kindOfName(local) != MediaKind::Disc;
}

QByteArray SmbStream::target(const QString &local)
{
    return kScheme + "://" + QUrl::toPercentEncoding(local, "/");
}

QString SmbStream::local(const QString &target)
{
    const QString head = QString::fromLatin1(kScheme) + QLatin1String("://");
    return target.startsWith(head) ? QUrl::fromPercentEncoding(target.mid(head.size()).toUtf8()) : target;
}

void SmbStream::learn(const QString &host, const QString &user, const QString &password)
{
    const QMutexLocker lock(&guard);
    logins.insert(host, {user, password});
}

void SmbStream::learnFrom(const QString &address)
{
    const QUrl url(address);
    if (url.scheme() == QLatin1String("smb") && !url.password().isEmpty())
        learn(url.host(), url.userName(QUrl::FullyDecoded), url.password(QUrl::FullyDecoded));
}

void SmbStream::onDenied(const std::function<void(const QString &, const QString &)> &tell)
{
    const QMutexLocker lock(&guard);
    denied = tell;
}
