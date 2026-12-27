#include "OneWindow.h"

#include "Remote.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

namespace {
const QString kService = QStringLiteral(LVXTN_APP_ID);
const QString kPath = QLatin1Char('/') + QString(kService).replace(QLatin1Char('.'), QLatin1Char('/'));
}

OneWindow::OneWindow(QObject *parent)
    : QObject(parent)
{
}

QStringList OneWindow::absolute(const QStringList &arguments)
{
    QStringList paths;
    for (const QString &argument : arguments) {
        if (Remote::isAddress(argument)) {
            paths << argument;
            continue;
        }
        const QUrl url(argument);
        paths << (url.isLocalFile() ? url.toLocalFile() : QFileInfo(argument).absoluteFilePath());
    }
    return paths;
}

bool OneWindow::claim(const QStringList &paths)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return true;
    // 窓口を先に用意する。名乗った瞬間に頼まれても、受け取れるように
    bus.registerObject(kPath, this, QDBusConnection::ExportScriptableSlots);
    const auto reply = bus.interface()->registerService(kService, QDBusConnectionInterface::DontQueueService);
    if (!reply.isValid() || reply.value() == QDBusConnectionInterface::ServiceRegistered)
        return true;
    bus.unregisterObject(kPath);

    QVariantMap platform;
    // 起動した側（ファイルの一覧など）からもらった印。これが無いと、窓を前に出せないデスクトップがある
    for (const char *name : {"XDG_ACTIVATION_TOKEN", "DESKTOP_STARTUP_ID"}) {
        if (const QString token = qEnvironmentVariable(name); !token.isEmpty()) {
            platform.insert(QStringLiteral("activation-token"), token);
            break;
        }
    }
    QStringList uris;
    for (const QString &path : paths)
        uris << (Remote::isAddress(path) ? QUrl(path) : QUrl::fromLocalFile(path)).toString(QUrl::FullyEncoded);
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, QStringLiteral("org.freedesktop.Application"),
                                                       paths.isEmpty() ? QStringLiteral("Activate") : QStringLiteral("Open"));
    if (!paths.isEmpty())
        call << uris;
    call << platform;
    // 相手が固まっているなら、待ち続けずに自分で開く
    return bus.call(call, QDBus::Block, 3000).type() == QDBusMessage::ErrorMessage;
}

void OneWindow::queue()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    bus.registerObject(kPath, this, QDBusConnection::ExportScriptableSlots);
    bus.interface()->registerService(kService, QDBusConnectionInterface::QueueService);
}

void OneWindow::takeToken(const QVariantMap &platformData)
{
    const QString token = platformData.value(QStringLiteral("activation-token")).toString();
    if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8()); // 次に窓を前に出す時、Qt が使う
}

void OneWindow::Activate(const QVariantMap &platformData)
{
    takeToken(platformData);
    emit asked({});
}

void OneWindow::Open(const QStringList &uris, const QVariantMap &platformData)
{
    takeToken(platformData);
    emit asked(absolute(uris));
}
