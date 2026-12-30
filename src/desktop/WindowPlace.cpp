#include "WindowPlace.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QEvent>
#include <QTemporaryFile>
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QWindow>

#ifdef LVXTN_PLACE_SESSION
#include <QtGui/qpa/qplatformwindow_p.h>
#endif

#include <algorithm>
#include <cstring>

namespace {
const QString kSize = QStringLiteral("window/size");
const QString kSpot = QStringLiteral("window/spot");
const QString kLarge = QStringLiteral("window/maximized");
const QString kFull = QStringLiteral("window/fullscreen");
const QString kSession = QStringLiteral("window/session");

bool wayland()
{
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

QString lockFile()
{
    QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return folder + QStringLiteral("/lvxtn-window.lock");
}
} // namespace

WindowPlace::WindowPlace(int argc, char **argv, bool carried)
    : m_arguments(argv, argv + argc)
    , m_lock(lockFile())
    , m_carried(carried)
{
    m_later.setSingleShot(true);
    m_later.setInterval(500);
    connect(&m_later, &QTimer::timeout, this, &WindowPlace::write);
    m_lock.setStaleLockTime(0); // 動いているかどうかだけで見分ける
    m_first = !carried && m_lock.tryLock(0);
#ifdef LVXTN_PLACE_SESSION
    const bool given = std::any_of(m_arguments.cbegin(), m_arguments.cend(), [](const char *a) { return std::strcmp(a, "-session") == 0; });
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    if (m_first && !given && qEnvironmentVariableIsSet("WAYLAND_DISPLAY") && (platform.isEmpty() || platform.startsWith("wayland"))) {
        // まだ QGuiApplication が無いので、設定の置き場の名前をここで渡す
        m_session = QSettings(QStringLiteral("lvxtn"), QStringLiteral("lvxtn")).value(kSession).toByteArray();
        if (!m_session.isEmpty()) {
            static char name[] = "-session";
            m_session += "_0"; // Qt は「印_鍵」の形で受け取る
            m_arguments.insert(m_arguments.begin() + 1, {name, m_session.data()});
        }
    }
#endif
    m_count = int(m_arguments.size());
    m_arguments.push_back(nullptr);
}

void WindowPlace::show(QWindow *window)
{
    m_window = window;
    const QSettings saved;
    QSize size = saved.value(kSize).toSize();
    if (size.isValid()) {
        QSize most;
        for (const QScreen *screen : QGuiApplication::screens())
            most = most.expandedTo(screen->availableSize());
        window->resize(size.boundedTo(most).expandedTo(window->minimumSize()));
    }
    if (m_first && !wayland() && saved.contains(kSpot)) {
        // 外したモニターの上には出さない
        const QRect spot(saved.value(kSpot).toPoint(), window->size());
        const auto screens = QGuiApplication::screens();
        if (std::any_of(screens.cbegin(), screens.cend(), [&](const QScreen *screen) { return screen->availableGeometry().contains(spot.center()); }))
            window->setPosition(spot.topLeft());
    }
#ifdef LVXTN_PLACE_SESSION
    // Qt の中だけの部品なので、組み立てた時と同じ版の時だけ使う
    if (m_first && std::strcmp(qVersion(), QT_VERSION_STR) == 0) {
        window->create();
        if (auto *native = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>())
            native->setSessionRestoreId(QStringLiteral("main"));
    }
#endif
    if (saved.value(kLarge).toBool())
        window->showMaximized();
    else
        window->show();
    if (!m_carried && saved.value(kFull).toBool()) // やめた時に戻る姿も覚えるので、画面側の関数を通す
        QMetaObject::invokeMethod(window, "setFullscreen", Q_ARG(bool, true));
    window->installEventFilter(this);
    if (window->isExposed() && !m_moved) {
        m_moved = true;
        QTimer::singleShot(250, this, &WindowPlace::toThisDesktop);
    }
    const auto later = [this] { m_later.start(); };
    connect(window, &QWindow::widthChanged, this, later);
    connect(window, &QWindow::heightChanged, this, later);
    connect(window, &QWindow::xChanged, this, later);
    connect(window, &QWindow::yChanged, this, later);
    connect(window, &QWindow::windowStateChanged, this, [this](Qt::WindowState state) {
        // 最大化してすぐ全画面にしても、戻る姿を残す
        if (!m_closing && (state == Qt::WindowMaximized || state == Qt::WindowNoState))
            QSettings().setValue(kLarge, state == Qt::WindowMaximized);
        m_later.start();
    });
    m_later.start();
}

bool WindowPlace::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::Expose && !m_moved && m_window->isExposed()) {
        m_moved = true;
        // 画面の側が前の場所へ置き終えてから移す
        QTimer::singleShot(250, this, &WindowPlace::toThisDesktop);
    }
    if (event->type() == QEvent::Close && !m_closing) {
        write();
        if (leaveFirst()) {
            event->ignore();
            return true;
        }
    }
    return QObject::eventFilter(object, event);
}

// 画面の側は、閉じた時の場所を覚える。全画面のままだと元の場所が残らないので、やめてから閉じる
bool WindowPlace::leaveFirst()
{
    if (!m_first || !wayland() || qGuiApp->sessionId().isEmpty() || !(m_window->windowStates() & Qt::WindowFullScreen))
        return false;
    m_closing = true;
    m_later.stop();
    QMetaObject::invokeMethod(m_window, "setFullscreen", Q_ARG(bool, false));
    QTimer::singleShot(120, m_window, [this] {
        m_window->close();
        m_closing = false; // 閉じるのを断られた時は、また初めから
    });
    return true;
}

void WindowPlace::write()
{
    if (!m_window || m_closing || !m_window->isVisible())
        return;
    QSettings saved;
    // 全画面と、しまっている時は、大きさと場所は、その前のものを覚えたままにする
    const Qt::WindowStates now = m_window->windowStates();
    if (!(now & Qt::WindowMinimized))
        saved.setValue(kFull, bool(now & Qt::WindowFullScreen));
    if (!(now & (Qt::WindowFullScreen | Qt::WindowMinimized))) {
        const bool large = now & Qt::WindowMaximized;
        saved.setValue(kLarge, large);
        if (!large) {
            saved.setValue(kSize, m_window->size());
            if (!wayland())
                saved.setValue(kSpot, m_window->position());
        }
    }
    if (m_first && wayland()) {
        if (const QString id = qGuiApp->sessionId(); !id.isEmpty())
            saved.setValue(kSession, id);
    }
}

// 画面の側（xdg-session-management）は、前に閉じた時の仮想デスクトップへ窓を戻す。
// 場所と大きさは戻してよいが、デスクトップは今見ている所にしたい（12-31 ユーザー指定）。
// アプリから決める仕組みは Wayland に無いので、KWin に小さなスクリプトを渡して移してもらう。
// KWin が無い・断られた時は、何もしない
void WindowPlace::toThisDesktop()
{
    if (!m_first || !wayland() || qGuiApp->sessionId().isEmpty())
        return; // 戻してもらっていなければ、もともと今のデスクトップに出る
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin")))
        return;
    auto *script = new QTemporaryFile(QDir::tempPath() + QStringLiteral("/lvxtn-desktop-XXXXXX.js"), this);
    if (!script->open()) {
        delete script;
        return;
    }
    script->write(QStringLiteral(
        "const pid = %1;\n"
        "for (const w of workspace.windowList()) {\n"
        "    if (w.pid !== pid || !w.normalWindow || w.onAllDesktops\n"
        "        || Array.from(w.desktops).includes(workspace.currentDesktop))\n"
        "        continue;\n"
        "    w.desktops = [workspace.currentDesktop];\n"
        "    workspace.activeWindow = w;\n"
        "}\n").arg(QCoreApplication::applicationPid()).toUtf8());
    script->flush();
    const QString plugin = QStringLiteral("lvxtn-desktop-%1").arg(QCoreApplication::applicationPid());
    const QString kwin = QStringLiteral("org.kde.KWin");
    const QString scripting = QStringLiteral("org.kde.kwin.Scripting");
    QDBusMessage load = QDBusMessage::createMethodCall(kwin, QStringLiteral("/Scripting"), scripting, QStringLiteral("loadScript"));
    load << script->fileName() << plugin;
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(load), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [=](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<int> reply = *call;
        const auto unload = [=] {
            bus.asyncCall(QDBusMessage::createMethodCall(kwin, QStringLiteral("/Scripting"), scripting, QStringLiteral("unloadScript")) << plugin);
            script->deleteLater();
        };
        if (reply.isError() || reply.value() < 0) {
            unload();
            return;
        }
        // KWin 6 では /Scripting/Script<番号>
        const QString path = QStringLiteral("/Scripting/Script%1").arg(reply.value());
        auto *ran = new QDBusPendingCallWatcher(
            bus.asyncCall(QDBusMessage::createMethodCall(kwin, path, QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run"))), this);
        connect(ran, &QDBusPendingCallWatcher::finished, this, [=](QDBusPendingCallWatcher *done) {
            done->deleteLater();
            QTimer::singleShot(1000, this, unload); // 走り終えるのを待ってから外す
        });
    });
}
