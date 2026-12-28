#include "Thumbnailer.h"

#include "Remote.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <optional>
#include <unistd.h>

namespace {

std::atomic_int held = 0;
std::atomic_bool quitting = false;

QString uriOf(const QString &path)
{
    return QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded(QUrl::FullyEncoded));
}

QString root()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails");
}

QString fileIn(const char *size, const QString &path)
{
    const QByteArray name = QCryptographicHash::hash(uriOf(path).toLatin1(), QCryptographicHash::Md5).toHex();
    return QStringLiteral("%1/%2/%3.png").arg(root(), QString::fromLatin1(size), QString::fromLatin1(name));
}

std::optional<QByteArray> run(const QString &program, const QStringList &arguments, const std::atomic_bool &cancelled, int longest = 15000)
{
    QProcess process;
    process.setChildProcessModifier([] { [[maybe_unused]] const int result = ::nice(10); });
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    // 壊れた動画で、いつまでも待たない
    for (int waited = 0; !process.waitForFinished(100); waited += 100) {
        if (process.state() == QProcess::NotRunning)
            return std::nullopt; // 始められなかった
        if (cancelled || quitting || waited > longest) {
            process.kill();
            process.waitForFinished(1000);
            return std::nullopt;
        }
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return std::nullopt;
    return process.readAllStandardOutput();
}

} // namespace

void Thumbnailer::hold(int change)
{
    held += change;
}

void Thumbnailer::quit()
{
    quitting = true;
}

bool Thumbnailer::partly(const QString &path)
{
    // KDE（kio-fuse）は、smb と sftp のほかは、開くとファイルを丸ごと取り寄せる
    static const QRegularExpression kde(QStringLiteral("^/run/user/\\d+/kio-fuse-[^/]+/([a-z0-9]+)/"));
    const QString kind = kde.match(path).captured(1);
    return kind.isEmpty() || kind == QLatin1String("smb") || kind == QLatin1String("sftp");
}

QString Thumbnailer::cacheFile(const QString &path)
{
    return fileIn("large", path);
}

namespace {
QImage take(const QString &path, double at, const std::atomic_bool &cancelled, int longest)
{
    const auto png = run(QStringLiteral("ffmpeg"),
                         {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin"),
                          QStringLiteral("-ss"), QString::number(std::max(0.0, at), 'f', 2),
                          QStringLiteral("-i"), Remote::direct(path) ? path : QStringLiteral("file:") + path,
                          QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-frames:v"), QStringLiteral("1"),
                          QStringLiteral("-vf"), QStringLiteral("scale=256:256:force_original_aspect_ratio=decrease"),
                          QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("-c:v"), QStringLiteral("png"),
                          QStringLiteral("-")},
                         cancelled, longest);
    QImage image;
    if (!png || !image.loadFromData(*png, "PNG"))
        return {};
    return image;
}
} // namespace

QImage Thumbnailer::frame(const QString &path, double at, const std::atomic_bool &cancelled)
{
    return take(path, at, cancelled, 15000);
}

QImage Thumbnailer::video(const QString &path, const std::atomic_bool &cancelled, From from)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return {};
    const QString changed = QString::number(info.lastModified().toSecsSinceEpoch());
    for (const char *size : {"large", "normal"}) {
        const QImage image(fileIn(size, path));
        if (!image.isNull() && image.text(QStringLiteral("Thumb::MTime")) == changed)
            return image;
    }

    if (from == From::Kept || (from == From::Away && !partly(path)))
        return {};
    while (from == From::Away && held > 0 && !cancelled && !quitting)
        QThread::msleep(200);
    if (cancelled || quitting)
        return {};
    const int longest = from == From::Away ? 40000 : 15000;
    const QString file = QStringLiteral("file:") + path;
    const auto length = run(QStringLiteral("ffprobe"),
                            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
                             QStringLiteral("format=duration"), QStringLiteral("-of"), QStringLiteral("csv=p=0"), file},
                            cancelled, longest);
    if (!length)
        return {};
    // 頭は真っ黒なことが多いので、1 割進んだ所を使う
    const double at = std::max(0.0, length->trimmed().toDouble() * 0.1);
    QImage image = take(path, at, cancelled, longest);
    if (image.isNull())
        return {};

    // 決まり: 持ち主だけが読める所に、元の場所と日時を書いて置く
    image.setText(QStringLiteral("Thumb::URI"), uriOf(path));
    image.setText(QStringLiteral("Thumb::MTime"), changed);
    image.setText(QStringLiteral("Software"), QStringLiteral("lvxtn"));
    const QString target = cacheFile(path);
    if (QDir().mkpath(QFileInfo(target).absolutePath())) {
        QSaveFile out(target);
        if (out.open(QIODevice::WriteOnly)) {
            out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            if (image.save(&out, "PNG"))
                out.commit();
        }
    }
    return image;
}
