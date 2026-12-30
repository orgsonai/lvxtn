#pragma once

#include <QMutex>

#include <atomic>
#include <memory>

class QObject;
class QQuickItem;
struct mpv_handle;

// libmpv の本体。操作する側（GUI のスレッド）と描く側（描画のスレッド）が共有し、
// 最後に手放した方が片付ける。描く側は必ず先に自分の描画用の部品を片付ける。
class MpvCore
{
public:
    static std::shared_ptr<MpvCore> create(bool audioOnly = false);
    ~MpvCore();

    mpv_handle *handle() const { return m_handle; }

    // libmpv からの知らせの届け先。消える前に nullptr を入れる
    void setPlayer(QObject *player);
    void setItem(QQuickItem *item);

    // 描く部品は、一度に 1 つしか作れない。窓を移る間、前のものが片付いたかを見る。真なら作ってよい
    bool claimRendering() { return !m_rendering.exchange(true); }
    void leaveRendering() { m_rendering = false; }

    // software: GPU ではなく CPU で描いている
    void notifyRendererReady(bool software);
    void notifyRendererFailed(const char *reason);

    static void onWakeup(void *core);
    static void onRenderUpdate(void *core);

private:
    explicit MpvCore(mpv_handle *handle);
    MpvCore(const MpvCore &) = delete;
    MpvCore &operator=(const MpvCore &) = delete;

    mpv_handle *m_handle;
    QMutex m_mutex;
    std::atomic<bool> m_rendering = false;
    QObject *m_player = nullptr;
    QQuickItem *m_item = nullptr;
};
