#include "MpvVideoItem.h"

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QtGui/qguiapplication_platform.h>

#include <mpv/render_gl.h>

#include <utility>

namespace {

// Mesa の llvmpipe・softpipe、Google の SwiftShader など、CPU で描く OpenGL か
bool softwareRenderer()
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    if (!context)
        return false;
    const auto *name = reinterpret_cast<const char *>(context->functions()->glGetString(GL_RENDERER));
    if (!name)
        return false;
    const QByteArray renderer = QByteArray(name).toLower();
    for (const char *soft : {"llvmpipe", "softpipe", "swiftshader", "software rasterizer"}) {
        if (renderer.contains(soft))
            return true;
    }
    return false;
}

void *glAddress(void *, const char *name)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

// ここの関数はすべて描画のスレッドで、OpenGL が使える状態で呼ばれる
class VideoRenderer : public QQuickFramebufferObject::Renderer
{
public:
    explicit VideoRenderer(std::shared_ptr<MpvCore> core)
        : m_core(std::move(core))
    {
        if (m_core)
            createContext();
    }

    ~VideoRenderer() override
    {
        // libmpv の本体より先に片付ける決まり
        if (m_context) {
            mpv_render_context_free(m_context);
            m_core->leaveRendering();
        }
    }

    void render() override
    {
        QOpenGLFramebufferObject *target = framebufferObject();
        // よその窓から移ってきた時は、前の窓が片付け終わるのを待つ
        if (!m_context && m_waiting) {
            createContext();
            if (m_waiting)
                update();
        }
        if (!m_context) {
            QOpenGLFunctions *gl = QOpenGLContext::currentContext()->functions();
            gl->glClearColor(0, 0, 0, 1);
            gl->glClear(GL_COLOR_BUFFER_BIT);
            return;
        }
        mpv_opengl_fbo fbo{int(target->handle()), target->width(), target->height(), 0};
        int flip = 0;
        int block = 0; // 次のコマの時刻を待たない。画面のほかの部分が止まるため
        mpv_render_param parameters[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        QQuickOpenGLUtils::resetOpenGLState();
        mpv_render_context_render(m_context, parameters);
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    void createContext()
    {
        m_waiting = !m_core->claimRendering();
        if (m_waiting)
            return;
        mpv_opengl_init_params gl{glAddress, nullptr};
        mpv_render_param parameters[4] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        // GPU で映像を読むために、画面の仕組みへのつながりを渡す
#if QT_CONFIG(wayland)
        if (auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
            parameters[2] = {MPV_RENDER_PARAM_WL_DISPLAY, wayland->display()};
#endif
#if QT_CONFIG(xcb)
        if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
            parameters[2] = {MPV_RENDER_PARAM_X11_DISPLAY, x11->display()};
#endif
        const int error = mpv_render_context_create(&m_context, m_core->handle(), parameters);
        if (error < 0) {
            m_context = nullptr;
            m_core->leaveRendering();
            m_core->notifyRendererFailed(mpv_error_string(error));
            return;
        }
        mpv_render_context_set_update_callback(m_context, &MpvCore::onRenderUpdate, m_core.get());
        m_core->notifyRendererReady(softwareRenderer());
    }

    std::shared_ptr<MpvCore> m_core;
    mpv_render_context *m_context = nullptr;
    bool m_waiting = false; // 前の窓の片付けを待っている
};

} // namespace

MpvVideoItem::MpvVideoItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
{
}

MpvVideoItem::~MpvVideoItem()
{
    if (m_core)
        m_core->setItem(nullptr);
}

void MpvVideoItem::setPlayer(MpvPlayer *player)
{
    if (m_player || !player)
        return;
    m_player = player;
    m_core = player->core();
    if (m_core)
        m_core->setItem(this);
    emit playerChanged();
}

void MpvVideoItem::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickFramebufferObject::itemChange(change, data);
    if (change != ItemSceneChange || !data.window)
        return;
    if (data.window->isSceneGraphInitialized())
        QMetaObject::invokeMethod(this, &MpvVideoItem::checkWindow, Qt::QueuedConnection);
    else
        connect(data.window, &QQuickWindow::sceneGraphInitialized, this, &MpvVideoItem::checkWindow,
                Qt::QueuedConnection);
}

// OpenGL 以外では createRenderer が一度も呼ばれない。黙って待ち続けないように、理由を出す
void MpvVideoItem::checkWindow()
{
    if (m_core && window() && window()->rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
        m_core->notifyRendererFailed("OpenGL で描いていません");
}

QQuickFramebufferObject::Renderer *MpvVideoItem::createRenderer() const
{
    return new VideoRenderer(m_core);
}
