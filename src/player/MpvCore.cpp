#include "MpvCore.h"

#include "SmbStream.h"

#include <QDebug>
#include <QMetaObject>
#include <QMutexLocker>
#include <QQuickItem>

#include <mpv/client.h>

MpvCore::MpvCore(mpv_handle *handle)
    : m_handle(handle)
{
}

std::shared_ptr<MpvCore> MpvCore::create(bool audioOnly)
{
    mpv_handle *handle = mpv_create();
    if (!handle) {
        qCritical("libmpv を始められませんでした。LC_NUMERIC が C になっているか確かめてください");
        return nullptr;
    }

    static constexpr const char *options[][2] = {
        {"hwdec", "auto-safe"},
        {"keep-open", "yes"}, // 終わっても最後の絵を残す
        {"idle", "yes"},
        {"disc-menu", "yes"}, // ディスクはメニューから始める
        {"osd-level", "0"},   // 表示はアプリの側で行う
        // 個人の mpv の設定やスクリプトで動きが変わらないようにする
        {"config", "no"},
        {"load-scripts", "no"},
        {"input-default-bindings", "no"},
        {"terminal", "no"},
        // 動画サイトは扱わない。つなぐのは、開いた場所だけ
        {"ytdl", "no"},
        {"network-timeout", "20"},
    };
    for (const auto &option : options) {
        const int error = mpv_set_option_string(handle, option[0], option[1]);
        if (error < 0)
            qWarning("mpv の設定 %s: %s", option[0], mpv_error_string(error));
    }
    // 音楽では絵を出さない。ジャケットはアプリの側で扱う
    mpv_set_option_string(handle, "vo", audioOnly ? "null" : "libmpv");
    if (audioOnly) {
        mpv_set_option_string(handle, "vid", "no");
        mpv_set_option_string(handle, "prefetch-playlist", "yes"); // 次の曲を先に開き、曲間をあけない
    }
    // 音量揃えで 12 dB より大きく上げる曲もある
    mpv_set_option_string(handle, "volume-gain-max", "150");
    mpv_request_log_messages(handle, "warn");

    const int error = mpv_initialize(handle);
    if (error < 0) {
        qCritical("libmpv の準備に失敗: %s", mpv_error_string(error));
        mpv_terminate_destroy(handle);
        return nullptr;
    }

    SmbStream::attach(handle);
    std::shared_ptr<MpvCore> core(new MpvCore(handle));
    mpv_set_wakeup_callback(handle, &MpvCore::onWakeup, core.get());
    return core;
}

MpvCore::~MpvCore()
{
    mpv_set_wakeup_callback(m_handle, nullptr, nullptr);
    mpv_terminate_destroy(m_handle);
}

void MpvCore::setPlayer(QObject *player)
{
    QMutexLocker lock(&m_mutex);
    m_player = player;
}

void MpvCore::setItem(QQuickItem *item)
{
    QMutexLocker lock(&m_mutex);
    m_item = item;
}

// 下の 4 つはどのスレッドからも呼ばれる。ここでは libmpv を触らず、GUI 側へ回すだけにする
void MpvCore::onWakeup(void *context)
{
    auto *core = static_cast<MpvCore *>(context);
    QMutexLocker lock(&core->m_mutex);
    if (core->m_player)
        QMetaObject::invokeMethod(core->m_player, "processEvents", Qt::QueuedConnection);
}

void MpvCore::onRenderUpdate(void *context)
{
    auto *core = static_cast<MpvCore *>(context);
    QMutexLocker lock(&core->m_mutex);
    if (core->m_item)
        QMetaObject::invokeMethod(core->m_item, "update", Qt::QueuedConnection);
}

void MpvCore::notifyRendererReady(bool software)
{
    QMutexLocker lock(&m_mutex);
    if (!m_player)
        return;
    // 開くより先に描き方を決める
    if (software)
        QMetaObject::invokeMethod(m_player, "lightenDrawing", Qt::QueuedConnection);
    QMetaObject::invokeMethod(m_player, "rendererReady", Qt::QueuedConnection);
}

void MpvCore::notifyRendererFailed(const char *reason)
{
    QMutexLocker lock(&m_mutex);
    if (m_player) {
        QMetaObject::invokeMethod(m_player, "rendererFailed", Qt::QueuedConnection,
                                  Q_ARG(QString, QString::fromUtf8(reason)));
    }
}
