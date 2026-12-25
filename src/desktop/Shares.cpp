#include "Shares.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <memory>

namespace {

constexpr int kPatience = 180000; // ミリ秒。パスワードを打つ間も待つ

QString tr(const char *text)
{
    return QCoreApplication::translate("Shares", text);
}

// 相手が返事をしないこともあるので、画面とは別の所で確かめる
void confirm(const QString &local, const Shares::Done &done)
{
    auto found = std::make_shared<bool>(false);
    QThread *thread = QThread::create([local, found] { *found = QFileInfo::exists(local); });
    QObject::connect(thread, &QThread::finished, qApp, [thread, found, local, done] {
        thread->deleteLater();
        done(*found ? local : QString(), *found ? QString() : tr(QT_TRANSLATE_NOOP("Shares", "つながりませんでした。場所の名前と、NAS の電源を確かめてください。")));
    });
    thread->start();
}

void run(const QStringList &arguments, const std::function<void(int code, const QString &out)> &done)
{
    auto *process = new QProcess(qApp);
    process->setStandardInputFile(QProcess::nullDevice()); // 端末で聞かれても答えられない
    QProcessEnvironment plain = QProcessEnvironment::systemEnvironment();
    plain.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8")); // 返事を読み取るため
    process->setProcessEnvironment(plain);
    QObject::connect(process, &QProcess::finished, qApp, [process, done](int code) {
        process->deleteLater();
        done(code, QString::fromUtf8(process->readAllStandardOutput()));
    });
    process->start(QStandardPaths::findExecutable(QStringLiteral("gio")), arguments);
}

void withGio(const QString &url, const Shares::Done &done)
{
    if (QStandardPaths::findExecutable(QStringLiteral("gio")).isEmpty()) {
        done({}, tr(QT_TRANSLATE_NOOP("Shares", "NAS へつなぐ部品（kio-fuse か gvfs）がありません。入れるか、先にフォルダとしてつないでください。")));
        return;
    }
    QUrl place(url);
    if (place.scheme().startsWith(QLatin1String("webdav")))
        place.setScheme(place.scheme().replace(QLatin1String("webdav"), QLatin1String("dav")));
    const QString address = QString::fromLatin1(place.toEncoded());
    // つないであると失敗で返るので、結果は次の「どこに見えるか」で決める
    run({QStringLiteral("mount"), address}, [address, done](int, const QString &) {
        run({QStringLiteral("info"), address}, [done](int, const QString &out) {
            for (const QString &row : out.split(QLatin1Char('\n'))) {
                if (row.startsWith(QLatin1String("local path: "))) {
                    confirm(row.mid(12), done);
                    return;
                }
            }
            done({}, tr(QT_TRANSLATE_NOOP("Shares", "つながりませんでした。パスワードが要る場所は、先にファイルの一覧（ファイルマネージャー）で開いてください。")));
        });
    });
}

} // namespace

void Shares::reach(const QString &url, const Done &done)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KIOFuse"), QStringLiteral("/org/kde/KIOFuse"),
                                                       QStringLiteral("org.kde.KIOFuse.VFS"), QStringLiteral("mountUrl"));
    QUrl place(url);
    if (place.scheme().startsWith(QLatin1String("dav")))
        place.setScheme(QLatin1String("web") + place.scheme()); // KDE での呼び方
    call << QString::fromLatin1(place.toEncoded());
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, kPatience), qApp);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, qApp, [url, done](QDBusPendingCallWatcher *self) {
        self->deleteLater();
        const QDBusPendingReply<QString> reply = *self;
        if (!reply.isError() && !reply.value().isEmpty()) {
            confirm(reply.value(), done);
            return;
        }
        // 部品が無い時は、もう片方に頼む。部品はあって断られた時は、そう伝える
        if (!reply.isError() || reply.error().name().startsWith(QLatin1String("org.kde"))) {
            done({}, tr(QT_TRANSLATE_NOOP("Shares", "つながりませんでした。場所の名前と、NAS の電源を確かめてください。")));
            return;
        }
        withGio(url, done);
    });
}
