#include "Awake.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

QDBusMessage saver(const char *method)
{
    return QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"),
                                          QStringLiteral("/org/freedesktop/ScreenSaver"),
                                          QStringLiteral("org.freedesktop.ScreenSaver"), QString::fromLatin1(method));
}

} // namespace

Awake::~Awake()
{
    release();
}

void Awake::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    if (!m_active)
        release();
    else if (!m_asking)
        ask();
}

void Awake::ask()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    m_asking = true;
    QDBusMessage call = saver("Inhibit");
    call << QCoreApplication::applicationName() << tr("動画か画像を表示しています");
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError()) {
            askPortal(); // Flatpak の中など
            return;
        }
        m_asking = false;
        m_cookie = reply.value();
        m_held = true;
        if (!m_active)
            release(); // 待っている間に、要らなくなった
    });
}

void Awake::askPortal()
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                       QStringLiteral("/org/freedesktop/portal/desktop"),
                                                       QStringLiteral("org.freedesktop.portal.Inhibit"),
                                                       QStringLiteral("Inhibit"));
    constexpr uint idle = 8;
    call << QString() << idle << QVariantMap{{QStringLiteral("reason"), tr("動画か画像を表示しています")}};
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_asking = false;
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError())
            return; // 頼める相手がいない
        m_request = reply.value().path();
        if (!m_active)
            release();
    });
}

void Awake::release()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (m_held) {
        QDBusMessage call = saver("UnInhibit");
        call << m_cookie;
        bus.send(call);
        m_held = false;
    }
    if (!m_request.isEmpty()) {
        bus.send(QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), m_request,
                                                QStringLiteral("org.freedesktop.portal.Request"),
                                                QStringLiteral("Close")));
        m_request.clear();
    }
}
